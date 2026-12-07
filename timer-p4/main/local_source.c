#include "local_source.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "esp_heap_caps.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "local_beans";

#define PARTITION "storage"
#define MOUNT_POINT "/storage"
#define FILE_PATH MOUNT_POINT "/beans.bin"
#define BAD_PATH MOUNT_POINT "/beans.bad" // the last file that didn't read, kept for a look
#define BLANK_CHECK 8192                  // LittleFS keeps its two superblocks in the first 8 KB
#define WRITE_WAIT_MS 5000

// the worker's notification bits
#define DO_WRITE (1u << 0)
#define DO_SAVE (1u << 1)

static SemaphoreHandle_t lock; // guards everything below
static local_beans_t *beans;   // in PSRAM
static bool loaded;            // the file system is mounted and the file read (or absent)
static const char *blocked;    // why changes are refused while not loaded, for the web page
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

/**
 * Loads the file, if there is one; false if it's there but can't be read or moved aside,
 * so it mustn't be overwritten. Only the worker calls it, before anything can change.
 */
static bool load(uint8_t *buf) {
  FILE *f = fopen(FILE_PATH, "rb");
  if (!f && errno == ENOENT) {
    set_state("no beans stored yet");
    return true;
  }
  if (!f) {
    set_state("%s can't be opened: %s; left as it is, changes refused", FILE_PATH, strerror(errno));
    ESP_LOGE(TAG, "%s can't be opened: %s", FILE_PATH, strerror(errno));
    return false;
  }
  size_t n = fread(buf, 1, LOCAL_FILE_MAX, f);
  bool longer = fgetc(f) != EOF;
  bool read_failed = ferror(f) != 0;
  fclose(f);
  if (read_failed) {
    set_state("reading %s failed; left as it is, changes refused", FILE_PATH);
    ESP_LOGE(TAG, "reading %s failed", FILE_PATH);
    return false;
  }
  xSemaphoreTake(lock, portMAX_DELAY);
  bool ok = !longer && local_beans_decode(beans, buf, n);
  xSemaphoreGive(lock);
  if (ok) {
    set_state("loaded %u bytes", (unsigned)n);
    return true;
  }
  // kept as beans.bad (replacing an older one) before the next change writes a new file
  unlink(BAD_PATH);
  if (rename(FILE_PATH, BAD_PATH) != 0) {
    set_state("%s is damaged and can't be moved aside: %s; changes refused", FILE_PATH, strerror(errno));
    ESP_LOGE(TAG, "%s is damaged and can't be moved aside: %s", FILE_PATH, strerror(errno));
    return false;
  }
  set_state("%s was damaged (%u bytes), kept as %s; starting without beans", FILE_PATH, (unsigned)n, BAD_PATH);
  ESP_LOGE(TAG, "%s is damaged, kept as %s, starting without beans", FILE_PATH, BAD_PATH);
  return true;
}

/** Whether the partition was never written: its first blocks all erased. */
static bool partition_blank(void) {
  const esp_partition_t *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, PARTITION);
  if (!part) return false;
  uint8_t chunk[256];
  for (size_t at = 0; at < BLANK_CHECK && at < part->size; at += sizeof(chunk)) {
    if (esp_partition_read(part, at, chunk, sizeof(chunk)) != ESP_OK) return false;
    for (size_t i = 0; i < sizeof(chunk); i++) {
      if (chunk[i] != 0xFF) return false;
    }
  }
  return true;
}

/**
 * Mounts the file system. Formats it only when the partition is blank (the first start):
 * one that holds anything else, e.g. from another LittleFS version, is left as it is.
 */
static esp_err_t mount(void) {
  esp_vfs_littlefs_conf_t conf = {
      .base_path = MOUNT_POINT,
      .partition_label = PARTITION,
      .format_if_mount_failed = false,
  };
  esp_err_t err = esp_vfs_littlefs_register(&conf);
  if (err == ESP_OK) return ESP_OK;
  if (!partition_blank()) {
    set_state("storage not mounted (%s) and not formatted: it holds data; changes refused", esp_err_to_name(err));
    ESP_LOGE(TAG, "storage not mounted (%s), not formatted: it holds data", esp_err_to_name(err));
    return err;
  }
  ESP_LOGI(TAG, "storage blank, formatting it");
  err = esp_littlefs_format(PARTITION);
  if (err == ESP_OK) err = esp_vfs_littlefs_register(&conf);
  if (err != ESP_OK) {
    set_state("storage blank, but formatting or mounting it failed: %s", esp_err_to_name(err));
    ESP_LOGE(TAG, "storage blank, but formatting or mounting it failed: %s", esp_err_to_name(err));
  }
  return err;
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
  const char *why = NULL; // the web page's answer to changes, when they can't be stored
  if (!buf) {
    set_state("no memory");
    why = "The display has no memory for the beans, see /diag.";
  } else if (mount() != ESP_OK) {
    why = "The display's storage couldn't be mounted and is left as it is, so nothing is lost; see /diag.";
  } else if (!load(buf)) {
    why = "The stored beans couldn't be read and are left as they are, so nothing is lost; see /diag.";
  }
  xSemaphoreTake(lock, portMAX_DELAY);
  loaded = !why;
  blocked = why;
  xSemaphoreGive(lock);
  if (!why) ESP_LOGI(TAG, "%u bags", beans->count);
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

local_edit_result_t local_source_edit(local_edit_t edit, void *arg, const char **message) {
  *message = NULL;
  if (!lock || !worker) {
    *message = "The beans storage didn't start, see /diag.";
    return LOCAL_EDIT_FAILED;
  }
  xSemaphoreTake(lock, portMAX_DELAY);
  const char *err = loaded ? edit(beans, arg) : blocked ? blocked : "The beans aren't loaded yet, try again.";
  bool refused = loaded && err;
  uint32_t mine = err ? 0 : ++changes;
  xSemaphoreGive(lock);
  if (err) {
    *message = err;
    return refused ? LOCAL_EDIT_REFUSED : LOCAL_EDIT_FAILED;
  }

  xTaskNotify(worker, DO_WRITE, eSetBits);
  for (int waited = 0; waited < WRITE_WAIT_MS; waited += 10) {
    xSemaphoreTake(lock, portMAX_DELAY);
    bool done = (int32_t)(announced - mine) >= 0; // written, and the display shows it
    bool failed = write_failed;
    xSemaphoreGive(lock);
    if (done && failed) *message = "Changed on the display, but writing it to flash failed, see /diag.";
    if (done) return failed ? LOCAL_EDIT_FAILED : LOCAL_EDIT_DONE;
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  // the change is made: the worker writes it and the display takes it in shortly
  *message = "Saved; the display will show it in a moment.";
  return LOCAL_EDIT_PENDING;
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
  unsigned stack = worker ? (unsigned)uxTaskGetStackHighWaterMark(worker) : 0;
  xSemaphoreTake(lock, portMAX_DELAY);
  snprintf(text, size,
           "\nBeans: stored on the display (no Open Beans), %u bags, %s; storage %u of %u KB used; "
           "task stack %u bytes never used\n",
           loaded ? beans->count : 0, state, (unsigned)(used / 1024), (unsigned)(total / 1024), stack);
  xSemaphoreGive(lock);
}
