#include "local_source.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "local_beans";

#define PARTITION "storage"
#define MOUNT_POINT "/storage"
#define FILE_PATH MOUNT_POINT "/beans.bin"
#define WRITE_WAIT_MS 5000

// the worker's notification bits
#define DO_WRITE (1u << 0)
#define DO_SAVE (1u << 1)

static SemaphoreHandle_t lock; // guards everything below
static local_beans_t *beans;   // in PSRAM
static bool loaded;            // the file system is mounted and the file read (or absent)
static uint32_t changes;       // counts the changes made
static uint32_t written;       // the changes written to flash so far
static uint32_t announced;     // the changes the display has taken in (on_changed returned)
static bool write_failed;      // the last write didn't make it
static char state[96] = "not started";
static TaskHandle_t worker;
static bean_changed_cb_t on_changed;

// the one save from the display under way: a recipe's four values
static volatile bool saving;
static int save_id;
static ui_recipe_t save_values;
static bean_saved_cb_t save_done;

// the same colours as Open Beans gives bags without a photo
static const uint32_t BAG_COLORS[] = {0xB5643C, 0x3F5E4A, 0x2F4A6B, 0x7A4E7E, 0x8C6D2F, 0x5B6770, 0x9A3B3B, 0x3D6E6A};

/** What /diag shows about the file system and the file. */
static void set_state(const char *format, ...) {
  char text[sizeof(state)];
  va_list args;
  va_start(args, format);
  vsnprintf(text, sizeof(text), format, args);
  va_end(args);
  xSemaphoreTake(lock, portMAX_DELAY);
  memcpy(state, text, sizeof(state));
  xSemaphoreGive(lock);
}

static ui_limits_t limits(float min, float max, float step) {
  ui_limits_t l = {min, max, step};
  return l;
}

static void to_ui_recipe(const local_recipe_t *r, ui_recipe_t *out) {
  memset(out, 0, sizeof(*out));
  snprintf(out->name, sizeof(out->name), "%s", r->name);
  out->dose = r->dose;
  out->yield = r->yield;
  out->grind = r->grind;
  out->time = (int)r->time;
  out->dose_limits = limits(LOCAL_DOSE_MIN, LOCAL_DOSE_MAX, LOCAL_DOSE_STEP);
  out->yield_limits = limits(LOCAL_YIELD_MIN, LOCAL_YIELD_MAX, LOCAL_YIELD_STEP);
  out->grind_limits = limits(LOCAL_GRIND_MIN, LOCAL_GRIND_MAX, LOCAL_GRIND_STEP);
  out->time_limits = limits(LOCAL_TIME_MIN, LOCAL_TIME_MAX, LOCAL_TIME_STEP);
}

void local_source_get(bean_list_t *out) {
  memset(out, 0, sizeof(*out));
  if (!lock) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  for (int b = 0; loaded && b < beans->count && b < UI_MAX_BEANS; b++) {
    const local_bag_t *bag = &beans->bags[b];
    ui_bean_t *ui = &out->beans[b];
    snprintf(ui->brand, sizeof(ui->brand), "%s", bag->roaster);
    snprintf(ui->name, sizeof(ui->name), "%s", bag->name);
    ui->bag_color = BAG_COLORS[(unsigned)bag->id % (sizeof(BAG_COLORS) / sizeof(BAG_COLORS[0]))];
    ui->photo = NULL; // the screens show the bag's colour instead
    for (int i = 0; i < bag->recipe_count && i < UI_MAX_RECIPES; i++) {
      to_ui_recipe(&bag->recipes[i], &ui->recipes[i]);
      out->recipe_ids[b][i] = bag->recipes[i].id;
    }
    ui->recipe_count = bag->recipe_count;
    out->bean_ids[b] = bag->id;
    out->count = b + 1;
  }
  xSemaphoreGive(lock);
}

/** Loads the file, if there is one. Only the worker calls it, before anything can change. */
static void load(uint8_t *buf) {
  FILE *f = fopen(FILE_PATH, "rb");
  if (!f) {
    set_state("no beans stored yet");
    return;
  }
  size_t n = fread(buf, 1, LOCAL_FILE_MAX, f);
  bool longer = fgetc(f) != EOF;
  fclose(f);
  xSemaphoreTake(lock, portMAX_DELAY);
  bool ok = !longer && local_beans_decode(beans, buf, n);
  xSemaphoreGive(lock);
  if (ok) {
    set_state("loaded %u bytes", (unsigned)n);
  } else {
    // left as it is until the next change overwrites it
    set_state("%s is damaged (%u bytes), starting without beans", FILE_PATH, (unsigned)n);
    ESP_LOGE(TAG, "%s is damaged, starting without beans", FILE_PATH);
  }
}

/** Writes the beans if anything changed since the last write. Only the worker calls it. */
static void write_out(uint8_t *buf) {
  xSemaphoreTake(lock, portMAX_DELAY);
  uint32_t upto = changes;
  size_t n = upto != written ? local_beans_encode(beans, buf, LOCAL_FILE_MAX) : 0;
  xSemaphoreGive(lock);
  if (upto == written) return;

  // LittleFS commits a file when it's closed: a power cut before keeps the old one whole
  bool ok = n > 0;
  FILE *f = ok ? fopen(FILE_PATH, "wb") : NULL;
  ok = f && fwrite(buf, 1, n, f) == n;
  if (f) ok &= fclose(f) == 0;
  if (ok) {
    set_state("written %u bytes", (unsigned)n);
  } else {
    set_state("writing %s failed: %s", FILE_PATH, strerror(errno));
    ESP_LOGE(TAG, "writing %s failed: %s", FILE_PATH, strerror(errno));
  }
  xSemaphoreTake(lock, portMAX_DELAY);
  written = upto;
  write_failed = !ok;
  xSemaphoreGive(lock);
}

/** The display's save: the values checked, stored and written. Only the worker calls it. */
static void save(uint8_t *buf) {
  xSemaphoreTake(lock, portMAX_DELAY);
  const char *err = local_beans_set_values(beans, save_id, save_values.dose, save_values.yield, save_values.grind,
                                           save_values.time);
  ui_recipe_t stored = save_values;
  int i;
  int b = local_beans_find_recipe(beans, save_id, &i);
  if (!err) {
    changes++;
    // the values as stored, rounded to tenths, with the name and limits they had
    stored.dose = beans->bags[b].recipes[i].dose;
    stored.yield = beans->bags[b].recipes[i].yield;
    stored.grind = beans->bags[b].recipes[i].grind;
    stored.time = (int)beans->bags[b].recipes[i].time;
  }
  xSemaphoreGive(lock);
  if (err) ESP_LOGW(TAG, "recipe %d not saved: %s", save_id, err);
  if (!err) write_out(buf);
  bool ok = !err && !write_failed;
  bean_saved_cb_t done = save_done;
  int id = save_id;
  saving = false;
  done(ok, id, &stored);
}

static void worker_task(void *arg) {
  uint8_t *buf = heap_caps_malloc(LOCAL_FILE_MAX, MALLOC_CAP_SPIRAM);
  esp_vfs_littlefs_conf_t conf = {
      .base_path = MOUNT_POINT,
      .partition_label = PARTITION,
      .format_if_mount_failed = true, // the first start: the partition was never used
  };
  esp_err_t err = buf ? esp_vfs_littlefs_register(&conf) : ESP_ERR_NO_MEM;
  if (err == ESP_OK) {
    load(buf);
    xSemaphoreTake(lock, portMAX_DELAY);
    loaded = true;
    xSemaphoreGive(lock);
    ESP_LOGI(TAG, "%u bags", beans->count);
  } else {
    set_state("storage not mounted: %s", esp_err_to_name(err));
    ESP_LOGE(TAG, "storage not mounted: %s", esp_err_to_name(err));
  }
  if (on_changed) on_changed();

  for (;;) {
    uint32_t bits = 0;
    xTaskNotifyWait(0, UINT32_MAX, &bits, portMAX_DELAY);
    if (!loaded) continue;
    if (bits & DO_SAVE) save(buf);
    write_out(buf); // also after the web page's changes
    if (on_changed) on_changed();
    xSemaphoreTake(lock, portMAX_DELAY);
    announced = written;
    xSemaphoreGive(lock);
  }
}

void local_source_start(bean_changed_cb_t changed) {
  on_changed = changed;
  beans = heap_caps_calloc(1, sizeof(*beans), MALLOC_CAP_SPIRAM);
  if (!beans) {
    snprintf(state, sizeof(state), "no memory");
    return;
  }
  local_beans_init(beans);
  lock = xSemaphoreCreateMutex();
  // writes to flash: the stack has to be in internal RAM
  if (xTaskCreate(worker_task, "local_beans", 6144, NULL, 3, &worker) != pdPASS) {
    set_state("task didn't start");
  }
}

const char *local_source_edit(local_edit_t edit, void *arg, bool *refused) {
  *refused = false;
  if (!lock || !worker) return "The beans storage didn't start, see /diag.";
  xSemaphoreTake(lock, portMAX_DELAY);
  const char *err = loaded ? edit(beans, arg) : "The beans aren't loaded, see /diag.";
  *refused = loaded && err;
  uint32_t mine = err ? 0 : ++changes;
  xSemaphoreGive(lock);
  if (err) return err;

  xTaskNotify(worker, DO_WRITE, eSetBits);
  for (int waited = 0; waited < WRITE_WAIT_MS; waited += 10) {
    xSemaphoreTake(lock, portMAX_DELAY);
    bool done = (int32_t)(announced - mine) >= 0; // written, and the display shows it
    bool failed = write_failed;
    xSemaphoreGive(lock);
    if (done) return failed ? "Changed on the display, but writing it to flash failed, see /diag." : NULL;
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  return "Changed on the display, but it isn't written to flash yet.";
}

bool local_source_save(int recipe_id, const ui_recipe_t *recipe, bean_saved_cb_t done) {
  if (saving || !worker || !loaded) return false;
  saving = true;
  save_id = recipe_id;
  save_values = *recipe;
  save_done = done;
  xTaskNotify(worker, DO_SAVE, eSetBits);
  return true;
}

void local_source_describe(char *text, size_t size) {
  if (!lock) {
    snprintf(text, size, "\nBeans: stored on the display, %s\n", state);
    return;
  }
  size_t total = 0, used = 0;
  esp_littlefs_info(PARTITION, &total, &used);
  xSemaphoreTake(lock, portMAX_DELAY);
  snprintf(text, size, "\nBeans: stored on the display (no Open Beans), %u bags, %s; storage %u of %u KB used\n",
           loaded ? beans->count : 0, state, (unsigned)(used / 1024), (unsigned)(total / 1024));
  xSemaphoreGive(lock);
}
