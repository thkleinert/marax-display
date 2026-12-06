#include "open_beans.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "libs/lodepng/lodepng.h" // LVGL's PNG decoder (CONFIG_LV_USE_LODEPNG)
#include "lvgl.h"
#include "net.h"
#include "secrets.h"

// An empty OPEN_BEANS_URL runs the display without Open Beans
#ifndef OPEN_BEANS_URL
#define OPEN_BEANS_URL ""
#endif
#ifndef OPEN_BEANS_TOKEN
#define OPEN_BEANS_TOKEN ""
#endif

static const char *TAG = "open_beans";

typedef struct {
  bean_list_t bags;
  char image_paths[UI_MAX_BEANS][128]; // the photo's path on the display API, "" without one
  int64_t synced_us; // esp_timer time of the last successful fetch, -1 never
  bool failing;      // the last fetch failed
} open_beans_list_t;

#define POLL_MS (60 * 1000)
#define MAX_BODY (256 * 1024) // the list (a dozen bags is about 10 KB) or a photo thumbnail
#define PHOTO_SIZE 240        // px, square; Open Beans offers 120 and 240
#define MAX_PHOTOS 32
#define TIMEOUT_MS 15000

static SemaphoreHandle_t lock;
static open_beans_list_t list = {.synced_us = -1};
static bean_changed_cb_t on_changed;
static TaskHandle_t fetcher;
static esp_err_t last_err; // of the last fetch, for the status page
static int last_status;
static char etag[72];      // only the fetch task touches it
static volatile bool etag_stale; // a save changed the list on the server

// A bag gets a steady colour from its id until bag photos are shown.
static const uint32_t BAG_COLORS[] = {0xB5643C, 0x3F5E4A, 0x2F4A6B, 0x7A4E7E, 0x8C6D2F, 0x5B6770, 0x9A3B3B, 0x3D6E6A};

/** Copies UTF-8 text, cut at a character boundary if it doesn't fit. */
static void copy_text(char *dst, size_t size, const char *src) {
  if (!src) src = "";
  size_t n = strlen(src);
  if (n >= size) {
    n = size - 1;
    while (n > 0 && ((unsigned char)src[n] & 0xC0) == 0x80) n--; // don't split a character
  }
  memcpy(dst, src, n);
  dst[n] = '\0';
}

static float number(const cJSON *obj, const char *key, float fallback) {
  const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, key);
  return cJSON_IsNumber(v) ? (float)v->valuedouble : fallback;
}

static ui_limits_t limits(const cJSON *all, const char *key) {
  const cJSON *l = cJSON_GetObjectItemCaseSensitive(all, key);
  ui_limits_t out = {number(l, "min", 0), number(l, "max", 0), number(l, "step", 0)};
  return out;
}

/** A recipe from the API, see DisplayRecipe in open-beans/app/lib/display.ts. */
static int parse_recipe(const cJSON *r, ui_recipe_t *out) {
  memset(out, 0, sizeof(*out));
  const cJSON *name = cJSON_GetObjectItemCaseSensitive(r, "name");
  const cJSON *style = cJSON_GetObjectItemCaseSensitive(r, "style");
  copy_text(out->name, sizeof(out->name), cJSON_IsString(name) ? name->valuestring : "");
  copy_text(out->style, sizeof(out->style), cJSON_IsString(style) ? style->valuestring : "");
  out->dose = number(r, "dose", 0);
  out->yield = number(r, "yield", 0);
  out->grind = number(r, "grind", 0);
  out->time = (int)(number(r, "time", 0) + 0.5f);
  const cJSON *l = cJSON_GetObjectItemCaseSensitive(r, "limits");
  out->dose_limits = limits(l, "dose");
  out->yield_limits = limits(l, "yield");
  out->grind_limits = limits(l, "grind");
  out->time_limits = limits(l, "time");
  return (int)number(r, "id", -1);
}

static bool parse_list(const char *body, open_beans_list_t *out) {
  cJSON *root = cJSON_Parse(body);
  const cJSON *beans = cJSON_GetObjectItemCaseSensitive(root, "beans");
  if (!cJSON_IsArray(beans)) {
    cJSON_Delete(root);
    return false;
  }
  out->bags.count = 0;
  const cJSON *b;
  cJSON_ArrayForEach(b, beans) {
    if (out->bags.count == UI_MAX_BEANS) break;
    ui_bean_t *bean = &out->bags.beans[out->bags.count];
    memset(bean, 0, sizeof(*bean));
    int id = (int)number(b, "id", -1);
    const cJSON *brand = cJSON_GetObjectItemCaseSensitive(b, "brand");
    const cJSON *name = cJSON_GetObjectItemCaseSensitive(b, "name");
    copy_text(bean->brand, sizeof(bean->brand), cJSON_IsString(brand) ? brand->valuestring : "");
    copy_text(bean->name, sizeof(bean->name), cJSON_IsString(name) ? name->valuestring : "");
    bean->bag_color = BAG_COLORS[(unsigned)id % (sizeof(BAG_COLORS) / sizeof(BAG_COLORS[0]))];
    const cJSON *r;
    cJSON_ArrayForEach(r, cJSON_GetObjectItemCaseSensitive(b, "recipes")) {
      if (bean->recipe_count == UI_MAX_RECIPES) break;
      out->bags.recipe_ids[out->bags.count][bean->recipe_count] = parse_recipe(r, &bean->recipes[bean->recipe_count]);
      bean->recipe_count++;
    }
    const cJSON *image = cJSON_GetObjectItemCaseSensitive(b, "image");
    copy_text(out->image_paths[out->bags.count], sizeof(out->image_paths[0]), cJSON_IsString(image) ? image->valuestring : "");
    out->bags.bean_ids[out->bags.count++] = id;
  }
  cJSON_Delete(root);
  return true;
}

typedef struct {
  char *body;
  size_t length;
  bool too_long;
  bool list; // the list fetch, whose ETag is kept
} response_t;

static esp_err_t on_http_event(esp_http_client_event_t *event) {
  response_t *resp = event->user_data;
  if (event->event_id == HTTP_EVENT_ON_HEADER && resp && resp->list && strcasecmp(event->header_key, "etag") == 0) {
    copy_text(etag, sizeof(etag), event->header_value); // kept only if the fetch succeeds, see fetch()
  } else if (event->event_id == HTTP_EVENT_ON_DATA && resp) {
    if (resp->length + event->data_len >= MAX_BODY) {
      resp->too_long = true;
    } else {
      memcpy(resp->body + resp->length, event->data, event->data_len);
      resp->length += event->data_len;
    }
  }
  return ESP_OK;
}

static esp_http_client_handle_t client_for(const char *path, esp_http_client_method_t method, response_t *resp) {
  char url[160];
  snprintf(url, sizeof(url), "%s%s", OPEN_BEANS_URL, path);
  esp_http_client_config_t config = {
      .url = url,
      .method = method,
      .timeout_ms = TIMEOUT_MS,
      .crt_bundle_attach = esp_crt_bundle_attach,
      .event_handler = on_http_event,
      .user_data = resp,
      .buffer_size = 2048,
  };
  esp_http_client_handle_t client = esp_http_client_init(&config);
  esp_http_client_set_header(client, "Authorization", "Bearer " OPEN_BEANS_TOKEN);
  esp_http_client_set_header(client, "Accept", "application/json");
  return client;
}

// Photos loaded so far, by path. Only the fetch task touches the table; a decoded photo
// is never freed, since a screen may still show it (a few dozen bags fit easily in PSRAM).
typedef struct {
  char path[128];
  const lv_image_dsc_t *dsc; // NULL: not loaded (yet), see failed
  bool failed;               // not offered or not decodable: shown as the bag's colour
} photo_t;
static photo_t photos[MAX_PHOTOS];
static int photo_count;

static photo_t *find_photo(const char *path) {
  for (int i = 0; i < photo_count; i++) {
    if (strcmp(photos[i].path, path) == 0) return &photos[i];
  }
  return NULL;
}

static void attach_photos(open_beans_list_t *l) {
  for (int i = 0; i < l->bags.count; i++) {
    photo_t *p = find_photo(l->image_paths[i]);
    l->bags.beans[i].photo = p ? p->dsc : NULL;
  }
}

/** A PNG as an RGB565 image for LVGL, in PSRAM. */
static const lv_image_dsc_t *decode_png(const char *png, size_t length) {
  // LVGL's lodepng hands back an lv_draw_buf_t, not bare pixels; its data holds packed RGB here
  unsigned char *out = NULL;
  unsigned w, h;
  unsigned err = lodepng_decode24(&out, &w, &h, (const unsigned char *)png, length);
  if (err) {
    ESP_LOGW(TAG, "photo not decodable: %s", lodepng_error_text(err));
    return NULL;
  }
  lv_draw_buf_t *decoded = (lv_draw_buf_t *)out;
  uint16_t *pixels = heap_caps_malloc((size_t)w * h * 2, MALLOC_CAP_SPIRAM);
  lv_image_dsc_t *dsc = heap_caps_calloc(1, sizeof(*dsc), MALLOC_CAP_SPIRAM);
  if (!pixels || !dsc) {
    heap_caps_free(pixels);
    heap_caps_free(dsc);
    lv_draw_buf_destroy(decoded);
    return NULL;
  }
  const unsigned char *rgb = decoded->data;
  for (size_t i = 0; i < (size_t)w * h; i++) {
    const unsigned char *p = &rgb[i * 3];
    pixels[i] = (uint16_t)(((p[0] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[2] >> 3));
  }
  lv_draw_buf_destroy(decoded);
  dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
  dsc->header.cf = LV_COLOR_FORMAT_RGB565;
  dsc->header.w = w;
  dsc->header.h = h;
  dsc->header.stride = w * 2;
  dsc->data_size = w * h * 2;
  dsc->data = (const uint8_t *)pixels;
  return dsc;
}

static esp_http_client_handle_t client_for(const char *path, esp_http_client_method_t method, response_t *resp);

/** Downloads the photos the list names that aren't loaded yet. True if any arrived. */
static bool load_photos(char *buf) {
  static char paths[UI_MAX_BEANS][128];
  xSemaphoreTake(lock, portMAX_DELAY);
  int count = list.bags.count;
  memcpy(paths, list.image_paths, sizeof(paths));
  xSemaphoreGive(lock);

  bool loaded = false;
  for (int i = 0; i < count; i++) {
    if (!paths[i][0] || find_photo(paths[i]) || photo_count == MAX_PHOTOS) continue;
    photo_t *p = &photos[photo_count++];
    copy_text(p->path, sizeof(p->path), paths[i]);
    char path[160];
    snprintf(path, sizeof(path), "%.127s?size=%d", paths[i], PHOTO_SIZE);
    response_t resp = {.body = buf};
    esp_http_client_handle_t client = client_for(path, HTTP_METHOD_GET, &resp);
    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    if (err == ESP_OK && status == 200 && !resp.too_long) p->dsc = decode_png(buf, resp.length);
    if (!p->dsc) {
      // a network error is tried again with the next list; an answer that isn't a photo isn't
      p->failed = err == ESP_OK;
      if (!p->failed) photo_count--;
      ESP_LOGW(TAG, "photo %s: %s, HTTP %d", paths[i], esp_err_to_name(err), status);
      continue;
    }
    loaded = true;
  }
  if (loaded) {
    xSemaphoreTake(lock, portMAX_DELAY);
    attach_photos(&list);
    xSemaphoreGive(lock);
  }
  return loaded;
}

/** One poll. Returns true when the list or the sync state changed. */
static bool fetch(char *buf) {
  response_t resp = {.body = buf, .list = true};
  esp_http_client_handle_t client = client_for("/api/display", HTTP_METHOD_GET, &resp);
  if (etag_stale) {
    etag_stale = false;
    etag[0] = '\0';
  }
  char known[sizeof(etag)];
  memcpy(known, etag, sizeof(known));
  if (known[0]) esp_http_client_set_header(client, "If-None-Match", known);
  esp_err_t err = esp_http_client_perform(client);
  int status = esp_http_client_get_status_code(client);
  esp_http_client_cleanup(client);

  static open_beans_list_t parsed; // only the fetch task uses it
  bool ok = err == ESP_OK && (status == 304 || (status == 200 && !resp.too_long));
  bool fresh = false;
  if (ok && status == 200) {
    buf[resp.length] = '\0';
    fresh = parse_list(buf, &parsed);
    ok = fresh;
  }
  if (!ok) {
    memcpy(etag, known, sizeof(etag)); // a failed answer's tag doesn't describe what we hold
    ESP_LOGW(TAG, "fetch failed: %s, HTTP %d%s", esp_err_to_name(err), status, resp.too_long ? ", too long" : "");
  }

  xSemaphoreTake(lock, portMAX_DELAY);
  last_err = err;
  last_status = status;
  bool changed = list.failing != !ok || list.synced_us < 0;
  list.failing = !ok;
  if (ok) list.synced_us = esp_timer_get_time();
  if (fresh) {
    attach_photos(&parsed);
    parsed.synced_us = list.synced_us;
    parsed.failing = false;
    list = parsed;
    changed = true;
    ESP_LOGI(TAG, "%u open bags", list.bags.count);
  }
  xSemaphoreGive(lock);
  return changed || ok; // the "synced" time moved too
}

static void fetch_task(void *arg) {
  char *buf = heap_caps_malloc(MAX_BODY, MALLOC_CAP_SPIRAM);
  for (;;) {
    if (net_connected() && buf) {
      if (fetch(buf) && on_changed) on_changed();
      if (load_photos(buf) && on_changed) on_changed();
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(POLL_MS));
    } else {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000)); // waiting for the network
    }
  }
}

bool open_beans_enabled(void) {
  return OPEN_BEANS_URL[0] != '\0';
}

void open_beans_start(bean_changed_cb_t changed) {
  lock = xSemaphoreCreateMutex();
  if (!open_beans_enabled()) {
    ESP_LOGI(TAG, "OPEN_BEANS_URL is empty, running without Open Beans");
    return;
  }
  on_changed = changed;
  xTaskCreate(fetch_task, "open_beans", 8192, NULL, 3, &fetcher);
}

void open_beans_get(bean_list_t *out) {
  xSemaphoreTake(lock, portMAX_DELAY);
  *out = list.bags;
  xSemaphoreGive(lock);
}

void open_beans_sync_text(char *text, size_t size) {
  xSemaphoreTake(lock, portMAX_DELAY);
  int64_t synced_us = list.synced_us;
  bool failing = list.failing;
  xSemaphoreGive(lock);
  if (synced_us < 0) {
    snprintf(text, size, "%s", failing ? "Open Beans isn't reachable" : "Loading from Open Beans\xE2\x80\xA6");
    return;
  }
  int minutes = (int)((esp_timer_get_time() - synced_us) / 60000000);
  if (failing) {
    snprintf(text, size, "Offline, synced %d min ago", minutes);
  } else if (minutes == 0) {
    snprintf(text, size, "Synced just now");
  } else {
    snprintf(text, size, "Synced %d min ago", minutes);
  }
}

void open_beans_describe(char *text, size_t size) {
  if (!open_beans_enabled()) {
    snprintf(text, size, "\nOpen Beans: not set up (OPEN_BEANS_URL is empty)\n");
    return;
  }
  xSemaphoreTake(lock, portMAX_DELAY);
  long long ago = list.synced_us < 0 ? -1 : (esp_timer_get_time() - list.synced_us) / 1000000;
  int loaded = 0, failed = 0;
  for (int i = 0; i < photo_count; i++) {
    loaded += photos[i].dsc != NULL;
    failed += photos[i].failed;
  }
  snprintf(text, size,
           "\nOpen Beans: %u open bags, %s, last answer %s / HTTP %d, synced %lld s ago, photos %d loaded, %d failed\n",
           list.bags.count, list.failing ? "FAILING" : "ok", esp_err_to_name(last_err), last_status, ago, loaded, failed);
  xSemaphoreGive(lock);
}

void open_beans_refresh(void) {
  if (fetcher) xTaskNotifyGive(fetcher);
}

typedef struct {
  int recipe_id;
  ui_recipe_t recipe;
  bean_saved_cb_t done;
} save_job_t;

static volatile bool saving;

static void save_task(void *arg) {
  save_job_t *job = arg;
  char body[128];
  snprintf(body, sizeof(body), "{\"dose\":%g,\"yield\":%g,\"grind\":%g,\"time\":%d}", job->recipe.dose,
           job->recipe.yield, job->recipe.grind, job->recipe.time);
  char path[48];
  snprintf(path, sizeof(path), "/api/display/recipes/%d", job->recipe_id);

  static char answer[2048];
  response_t resp = {.body = answer};
  esp_http_client_handle_t client = client_for(path, HTTP_METHOD_PATCH, &resp);
  esp_http_client_set_header(client, "Content-Type", "application/json");
  esp_http_client_set_post_field(client, body, strlen(body));
  esp_err_t err = esp_http_client_perform(client);
  int status = esp_http_client_get_status_code(client);
  esp_http_client_cleanup(client);

  ui_recipe_t stored = job->recipe;
  bool ok = err == ESP_OK && status == 200 && !resp.too_long && resp.length < sizeof(answer);
  if (ok) {
    answer[resp.length] = '\0';
    cJSON *r = cJSON_Parse(answer);
    ok = r != NULL;
    if (ok) parse_recipe(r, &stored); // the values as Open Beans stored them, snapped to the steps
    cJSON_Delete(r);
  }
  if (ok) {
    xSemaphoreTake(lock, portMAX_DELAY);
    for (int b = 0; b < list.bags.count; b++) {
      for (int i = 0; i < list.bags.beans[b].recipe_count; i++) {
        if (list.bags.recipe_ids[b][i] == job->recipe_id) list.bags.beans[b].recipes[i] = stored;
      }
    }
    etag_stale = true; // the list on the server changed with it
    xSemaphoreGive(lock);
    ESP_LOGI(TAG, "recipe %d saved: %s", job->recipe_id, body);
  } else {
    ESP_LOGW(TAG, "saving recipe %d failed: %s, HTTP %d", job->recipe_id, esp_err_to_name(err), status);
  }
  job->done(ok, job->recipe_id, &stored);
  free(job);
  saving = false;
  vTaskDelete(NULL);
}

bool open_beans_save(int recipe_id, const ui_recipe_t *recipe, bean_saved_cb_t done) {
  if (saving || !open_beans_enabled()) return false;
  save_job_t *job = malloc(sizeof(*job));
  if (!job) return false;
  job->recipe_id = recipe_id;
  job->recipe = *recipe;
  job->done = done;
  saving = true;
  if (xTaskCreate(save_task, "open_beans_save", 8192, job, 3, NULL) != pdPASS) {
    free(job);
    saving = false;
    return false;
  }
  return true;
}
