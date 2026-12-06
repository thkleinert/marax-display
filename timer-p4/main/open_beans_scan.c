#include "open_beans_scan.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "open_beans.h" // open_beans_enabled
#include "secrets.h"

// An empty OPEN_BEANS_URL runs the display without Open Beans
#ifndef OPEN_BEANS_URL
#define OPEN_BEANS_URL ""
#endif
#ifndef OPEN_BEANS_TOKEN
#define OPEN_BEANS_TOKEN ""
#endif

static const char *TAG = "open_beans_scan";

#define CONNECT_TIMEOUT_MS 15000 // connecting and sending
#define SCAN_WAIT_MS 180000      // the server gives up after 150 s
#define ADD_WAIT_MS 45000        // fetching the shop photo takes up to 10 s
#define SLICE_MS 1000            // waits in slices, to notice a cancel
#define CHUNK 8192               // the photo goes out in pieces of this size
#define MAX_ANSWER 4096
#define HEAD_SIZE 1536 // the form's fields before the photo

// A photo shared by the app and the tasks sending it, freed by whoever lets go last.
typedef struct {
  uint8_t *data;
  size_t size;
  int users;
} photo_t;

typedef struct {
  uint32_t id;
  photo_t *photo;
  open_beans_found_t found;
  open_beans_scanned_cb_t scanned;
  open_beans_added_cb_t added;
  bool finish; // runs to its end even when cancelled: adding a bag
} job_t;

static SemaphoreHandle_t lock;      // guards the photos and the job ids
static QueueHandle_t queue;         // jobs for the worker, which runs one at a time
static char *answer;                // the worker's, in PSRAM
static char *head;
static photo_t *kept;               // the last scan's photo, for adding the bag
static uint32_t jobs;               // the last job handed out
static volatile uint32_t current;   // the job still wanted, 0 for none
static char last[240] = "not used since the start"; // the last request, for /diag

static void worker(void *arg);

static void setup(void) {
  if (lock) return;
  lock = xSemaphoreCreateMutex();
  queue = xQueueCreate(4, sizeof(job_t *));
  answer = heap_caps_malloc(MAX_ANSWER, MALLOC_CAP_SPIRAM);
  head = heap_caps_malloc(HEAD_SIZE, MALLOC_CAP_SPIRAM);
  // its stack in PSRAM, as internal RAM is what TLS needs: so it mustn't write to flash (NVS)
  xTaskCreateWithCaps(worker, "ob_scan", 8192, NULL, 3, NULL, MALLOC_CAP_SPIRAM);
  // a scan waits up to 2.5 minutes in one-second slices; each would log a warning
  esp_log_level_set("HTTP_CLIENT", ESP_LOG_ERROR);
}

static void release(photo_t *p) {
  if (!p) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  bool last = --p->users == 0;
  xSemaphoreGive(lock);
  if (last) {
    free(p->data);
    free(p);
  }
}

static bool wanted(const job_t *job) {
  return job->finish || job->id == current;
}

/** Copies a JSON string member, cut at a character boundary if it doesn't fit. */
static void copy_member(char *dst, size_t size, const cJSON *obj, const char *key) {
  const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, key);
  const char *src = cJSON_IsString(v) ? v->valuestring : "";
  size_t n = strlen(src);
  if (n >= size) {
    n = size - 1;
    while (n > 0 && ((unsigned char)src[n] & 0xC0) == 0x80) n--;
  }
  memcpy(dst, src, n);
  dst[n] = '\0';
}

typedef struct {
  const void *data;
  size_t size;
} part_t;

/**
 * POSTs the parts as one body and reads the answer into answer (NUL-terminated). Waits
 * up to wait_ms for the answer in slices, giving up early when the job is cancelled.
 */
static esp_err_t post(const job_t *job, const char *path, const char *type, const part_t *parts, int count, int wait_ms,
                      char *answer, size_t answer_size, int *status) {
  char url[160];
  snprintf(url, sizeof(url), "%s%s", OPEN_BEANS_URL, path);
  esp_http_client_config_t config = {
      .url = url,
      .method = HTTP_METHOD_POST,
      .timeout_ms = CONNECT_TIMEOUT_MS,
      .crt_bundle_attach = esp_crt_bundle_attach,
      .buffer_size = 2048,
  };
  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (!client) return ESP_ERR_NO_MEM;
  esp_http_client_set_header(client, "Authorization", "Bearer " OPEN_BEANS_TOKEN);
  esp_http_client_set_header(client, "Accept", "application/json");
  esp_http_client_set_header(client, "Content-Type", type);

  size_t total = 0;
  for (int i = 0; i < count; i++) total += parts[i].size;
  *status = 0;
  answer[0] = '\0';
  size_t heap_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  size_t heap_block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  int64_t started = esp_timer_get_time();
  esp_err_t err = esp_http_client_open(client, (int)total);
  int tls_error = 0, tls_flags = 0;
  if (err != ESP_OK) esp_http_client_get_and_clear_last_tls_error(client, &tls_error, &tls_flags);
  for (int i = 0; err == ESP_OK && i < count; i++) {
    const char *data = parts[i].data;
    for (size_t sent = 0; err == ESP_OK && sent < parts[i].size;) {
      if (!wanted(job)) {
        err = ESP_ERR_INVALID_STATE;
        break;
      }
      int n = parts[i].size - sent > CHUNK ? CHUNK : (int)(parts[i].size - sent);
      int written = esp_http_client_write(client, data + sent, n);
      if (written <= 0) err = ESP_FAIL;
      else sent += written;
    }
  }

  if (err == ESP_OK) {
    esp_http_client_set_timeout_ms(client, SLICE_MS);
    int64_t deadline = esp_timer_get_time() + (int64_t)wait_ms * 1000;
    for (;;) {
      int64_t got = esp_http_client_fetch_headers(client);
      if (got >= 0) break;
      if (got != -ESP_ERR_HTTP_EAGAIN) {
        err = ESP_FAIL;
        break;
      }
      if (!wanted(job)) {
        err = ESP_ERR_INVALID_STATE;
        break;
      }
      if (esp_timer_get_time() > deadline) {
        err = ESP_ERR_TIMEOUT;
        break;
      }
    }
  }
  if (err == ESP_OK) {
    *status = esp_http_client_get_status_code(client);
    esp_http_client_set_timeout_ms(client, CONNECT_TIMEOUT_MS);
    size_t length = 0;
    for (;;) {
      int n = esp_http_client_read(client, answer + length, answer_size - 1 - length);
      if (n <= 0) break;
      length += n;
      if (length == answer_size - 1) break; // cut: the JSON won't parse, which is handled
    }
    answer[length] = '\0';
  }
  snprintf(last, sizeof(last),
           "POST %s at %lld s: %s, HTTP %d after %lld s, %u bytes sent; TLS error 0x%x/0x%x; internal RAM free %u KB, "
           "largest %u KB",
           path, started / 1000000, esp_err_to_name(err), *status, (esp_timer_get_time() - started) / 1000000,
           (unsigned)total, tls_error, tls_flags, (unsigned)(heap_free / 1024), (unsigned)(heap_block / 1024));
  ESP_LOGI(TAG, "%s", last);
  esp_http_client_close(client);
  esp_http_client_cleanup(client);
  return err;
}

/** The message of an {"error": "..."} answer, or fallback. */
static void error_message(const char *answer, const char *fallback, char *out, size_t size) {
  cJSON *root = cJSON_Parse(answer);
  const cJSON *e = cJSON_GetObjectItemCaseSensitive(root, "error");
  snprintf(out, size, "%s", cJSON_IsString(e) && e->valuestring[0] ? e->valuestring : fallback);
  cJSON_Delete(root);
}

/** What a scan's answer means for the screen: a title and message unless it worked. */
static bool read_scan(esp_err_t err, int status, open_beans_found_t *found, char *title, size_t title_size,
                      char *message, size_t message_size) {
  if (err == ESP_OK && status == 200) {
    cJSON *root = cJSON_Parse(answer);
    bool ok = false;
    if (cJSON_IsObject(root)) {
      copy_member(found->brand, sizeof(found->brand), root, "brand");
      copy_member(found->name, sizeof(found->name), root, "name");
      copy_member(found->shop_image_url, sizeof(found->shop_image_url), root, "shopImageUrl");
      copy_member(found->shop_image_signature, sizeof(found->shop_image_signature), root, "shopImageSignature");
      // a shop photo address too long to keep whole would be refused when adding
      const cJSON *url = cJSON_GetObjectItemCaseSensitive(root, "shopImageUrl");
      if (cJSON_IsString(url) && strlen(url->valuestring) >= sizeof(found->shop_image_url)) {
        found->shop_image_url[0] = found->shop_image_signature[0] = '\0';
      }
      ok = found->brand[0] && found->name[0];
      if (!ok) {
        snprintf(title, title_size, "Couldn't read the label");
        snprintf(message, message_size, "%s",
                 found->brand[0] || found->name[0]
                     ? "Only part of the label could be read. Hold it flat towards the screen and try again."
                     : "Hold the label flat towards the screen, a little further away, and try again.");
      }
    } else {
      snprintf(title, title_size, "Couldn't read the label");
      snprintf(message, message_size, "Open Beans answered something unexpected, try again.");
    }
    cJSON_Delete(root);
    return ok;
  }
  if (err == ESP_ERR_TIMEOUT) {
    snprintf(title, title_size, "No answer");
    snprintf(message, message_size, "Open Beans didn't answer within three minutes, try again.");
  } else if (err != ESP_OK) {
    snprintf(title, title_size, "Open Beans isn't reachable");
    snprintf(message, message_size, "Check the WiFi and try again (%s).", esp_err_to_name(err));
  } else if (status == 404) {
    // scanning off, or an Open Beans without the display's scan route yet
    snprintf(title, title_size, "Scanning isn't set up");
    snprintf(message, message_size, "Open Beans doesn't scan bags for the display yet. It needs the display "
                                    "scan update and an Anthropic API key.");
  } else if (status == 422) {
    snprintf(title, title_size, "Couldn't read the label");
    error_message(answer, "This photo couldn't be read, try another one.", message, message_size);
  } else if (status == 413) {
    snprintf(title, title_size, "Photo too large");
    snprintf(message, message_size, "Open Beans takes photos up to 3.75 MB.");
  } else if (status == 401) {
    snprintf(title, title_size, "Open Beans refused the display");
    snprintf(message, message_size, "The display's token doesn't match DISPLAY_TOKEN in Open Beans.");
  } else {
    snprintf(title, title_size, "The scan didn't work");
    char fallback[48];
    snprintf(fallback, sizeof(fallback), "Open Beans answered HTTP %d, try again.", status);
    error_message(answer, fallback, message, message_size);
  }
  return false;
}

static void run_scan(job_t *job) {
  char title[48] = "", message[160] = "";
  int status = 0;
  esp_err_t err = ESP_ERR_INVALID_STATE;
  part_t body = {job->photo->data, job->photo->size};
  if (wanted(job)) {
    err = post(job, "/api/display/scan", "image/jpeg", &body, 1, SCAN_WAIT_MS, answer, MAX_ANSWER, &status);
  }
  bool ok = read_scan(err, status, &job->found, title, sizeof(title), message, sizeof(message));
  if (wanted(job)) job->scanned(job->id, ok, &job->found, title, message);
}

/** Appends to the form's head; false once it doesn't fit. */
static bool append(size_t *used, const char *format, ...) {
  if (*used >= HEAD_SIZE) return false;
  va_list args;
  va_start(args, format);
  int n = vsnprintf(head + *used, HEAD_SIZE - *used, format, args);
  va_end(args);
  if (n < 0 || *used + n >= HEAD_SIZE) {
    *used = HEAD_SIZE;
    return false;
  }
  *used += n;
  return true;
}

static void run_add(job_t *job) {
  char boundary[40], type[80], tail[64], message[160] = "";
  snprintf(boundary, sizeof(boundary), "marax-display-%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
  snprintf(type, sizeof(type), "multipart/form-data; boundary=%s", boundary);
  // the fields come from Open Beans' own answer, without line breaks or the boundary
  const char *field = "--%s\r\nContent-Disposition: form-data; name=\"%s\"\r\n\r\n%s\r\n";
  size_t used = 0;
  bool fits = append(&used, field, boundary, "brand", job->found.brand) &&
              append(&used, field, boundary, "name", job->found.name);
  if (job->found.shop_image_url[0]) {
    fits = fits && append(&used, field, boundary, "shopImageUrl", job->found.shop_image_url) &&
           append(&used, field, boundary, "shopImageSignature", job->found.shop_image_signature);
  }
  if (job->photo) {
    fits = fits && append(&used,
                          "--%s\r\nContent-Disposition: form-data; name=\"photo\"; filename=\"scan.jpg\"\r\n"
                          "Content-Type: image/jpeg\r\n\r\n",
                          boundary);
  }
  snprintf(tail, sizeof(tail), "%s--%s--\r\n", job->photo ? "\r\n" : "", boundary);
  part_t parts[3] = {{head, used}};
  int count = 1;
  if (job->photo) parts[count++] = (part_t){job->photo->data, job->photo->size};
  parts[count++] = (part_t){tail, strlen(tail)};

  int status = 0;
  esp_err_t err = ESP_ERR_INVALID_SIZE;
  if (fits) err = post(job, "/api/display/beans", type, parts, count, ADD_WAIT_MS, answer, MAX_ANSWER, &status);
  bool ok = false;
  int id = -1;
  if (err == ESP_OK && status == 201) {
    cJSON *root = cJSON_Parse(answer);
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(root, "id");
    ok = cJSON_IsNumber(v);
    if (ok) id = v->valueint;
    cJSON_Delete(root);
    if (!ok) snprintf(message, sizeof(message), "Open Beans answered something unexpected.");
  } else if (err != ESP_OK) {
    snprintf(message, sizeof(message), "Couldn't reach Open Beans, try again.");
  } else if (status == 404) {
    snprintf(message, sizeof(message), "This Open Beans can't add bags from the display yet.");
  } else {
    char fallback[48];
    snprintf(fallback, sizeof(fallback), "Open Beans answered HTTP %d.", status);
    error_message(answer, fallback, message, sizeof(message));
  }
  // the bag may be added even when nobody waits for it any more: the app picks it then too
  job->added(job->id, ok, id, message);
}

static void worker(void *arg) {
  for (;;) {
    job_t *job;
    xQueueReceive(queue, &job, portMAX_DELAY);
    if (job->added) {
      run_add(job);
    } else {
      run_scan(job);
    }
    release(job->photo);
    free(job);
  }
}

/** Hands the job to the worker; the job's photo must already count the job as a user. */
static uint32_t start(job_t *job) {
  xSemaphoreTake(lock, portMAX_DELAY);
  uint32_t id = ++jobs ? jobs : ++jobs;
  job->id = id;
  current = id; // a scan still running ahead of it stops waiting within a second
  xSemaphoreGive(lock);
  if (!answer || !head || xQueueSend(queue, &job, 0) != pdTRUE) {
    release(job->photo);
    free(job);
    return 0;
  }
  return id; // the worker may have freed the job already
}

uint32_t open_beans_scan(uint8_t *jpeg, size_t size, open_beans_scanned_cb_t done) {
  if (!open_beans_enabled()) {
    free(jpeg);
    return 0;
  }
  setup();
  photo_t *photo = calloc(1, sizeof(*photo));
  job_t *job = calloc(1, sizeof(*job));
  if (!photo || !job) {
    free(photo);
    free(job);
    free(jpeg);
    return 0;
  }
  *photo = (photo_t){jpeg, size, 2}; // kept, and sent by the job
  xSemaphoreTake(lock, portMAX_DELAY);
  photo_t *old = kept;
  kept = photo;
  xSemaphoreGive(lock);
  release(old);
  job->photo = photo;
  job->scanned = done;
  return start(job);
}

uint32_t open_beans_add(const open_beans_found_t *found, open_beans_added_cb_t done) {
  if (!open_beans_enabled()) return 0;
  setup();
  job_t *job = calloc(1, sizeof(*job));
  if (!job) return 0;
  job->found = *found;
  job->added = done;
  job->finish = true;
  xSemaphoreTake(lock, portMAX_DELAY);
  job->photo = kept;
  if (kept) kept->users++;
  xSemaphoreGive(lock);
  return start(job);
}

void open_beans_scan_describe(char *text, size_t size) {
  snprintf(text, size, "Open Beans scan: %s\n", open_beans_enabled() ? last : "not set up");
}

void open_beans_scan_cancel(void) {
  if (!open_beans_enabled()) return; // no worker to stop, and none to start
  setup();
  xSemaphoreTake(lock, portMAX_DELAY);
  current = 0;
  photo_t *old = kept;
  kept = NULL;
  xSemaphoreGive(lock);
  release(old);
}
