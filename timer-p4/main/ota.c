#include "ota.h"

#include <stdio.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "board.h"
#include "camera.h"
#include "machine_link.h"
#include "net.h"
#include "bean_source.h"
#include "web_server.h"
#include "secrets.h"

static const char *TAG = "ota";

/** Compares in the same time whatever the guess, so timing doesn't give it away. */
static bool same_secret(const char *a, const char *b) {
  size_t la = strlen(a), lb = strlen(b);
  unsigned char diff = la != lb;
  for (size_t i = 0; i < la; i++) diff |= (unsigned char)a[i] ^ (unsigned char)(i < lb ? b[i] : 0);
  return diff == 0;
}

static esp_err_t send_error(httpd_req_t *req, const char *status, const char *text) {
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, "text/plain");
  return httpd_resp_sendstr(req, text);
}

static esp_err_t status_get(httpd_req_t *req) {
  const esp_app_desc_t *app = esp_app_get_description();
  const esp_partition_t *running = esp_ota_get_running_partition();
  static char text[4096]; // the server handles one request at a time
  int used = snprintf(text, sizeof(text), "MaraX Display %s\nbuilt %s %s\nrunning from %s\nup %lld s\n", app->version,
           app->date, app->time, running->label, esp_timer_get_time() / 1000000);
  used += strlen(text + used);
  if ((size_t)used < sizeof(text)) {
    bean_source_describe(text + used, sizeof(text) - used);
    used += strlen(text + used);
  }
  if ((size_t)used < sizeof(text)) {
    machine_describe(text + used, sizeof(text) - used);
    used += strlen(text + used);
  }
  if ((size_t)used < sizeof(text)) {
    board_describe(text + used, sizeof(text) - used);
    used += strlen(text + used);
  }
  if ((size_t)used < sizeof(text)) {
    camera_describe(text + used, sizeof(text) - used);
    used += strlen(text + used);
  }
  if ((size_t)used < sizeof(text)) {
    snprintf(text + used, sizeof(text) - used,
             "PSRAM free %u KB, largest block %u KB; internal RAM free %u KB, largest block %u KB, lowest %u KB\n",
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
             (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
    used += strlen(text + used);
  }
  if ((size_t)used < sizeof(text)) bean_source_describe_scan(text + used, sizeof(text) - used);
  httpd_resp_set_type(req, "text/plain");
  return httpd_resp_sendstr(req, text);
}

bool ota_password_ok(httpd_req_t *req) {
  char password[96] = "";
  if (httpd_req_get_hdr_value_str(req, "X-OTA-Password", password, sizeof(password)) == ESP_OK &&
      same_secret(password, OTA_PASSWORD)) {
    return true;
  }
  send_error(req, "401 Unauthorized", "Wrong or missing X-OTA-Password.\n");
  return false;
}

static esp_err_t ota_post(httpd_req_t *req) {
  if (!ota_password_ok(req)) return ESP_OK;
  const esp_partition_t *slot = esp_ota_get_next_update_partition(NULL);
  if (!slot || req->content_len == 0 || req->content_len > slot->size) {
    return send_error(req, "400 Bad Request", "No build, or it doesn't fit.\n");
  }
  ESP_LOGI(TAG, "receiving %u bytes into %s", (unsigned)req->content_len, slot->label);

  esp_ota_handle_t ota;
  if (esp_ota_begin(slot, OTA_WITH_SEQUENTIAL_WRITES, &ota) != ESP_OK) {
    return send_error(req, "500 Internal Server Error", "Couldn't start the update.\n");
  }
  static char chunk[4096]; // one update at a time: the server handles one request at once
  size_t left = req->content_len;
  while (left > 0) {
    int n = httpd_req_recv(req, chunk, left < sizeof(chunk) ? left : sizeof(chunk));
    if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
    if (n <= 0 || esp_ota_write(ota, chunk, n) != ESP_OK) {
      esp_ota_abort(ota);
      return send_error(req, "500 Internal Server Error", "The upload broke off.\n");
    }
    left -= n;
  }
  if (esp_ota_end(ota) != ESP_OK) {
    return send_error(req, "400 Bad Request", "That isn't a valid build for this board.\n");
  }
  esp_ota_set_boot_partition(slot);
  httpd_resp_sendstr(req, "Updated, restarting.\n");
  ESP_LOGI(TAG, "update written, restarting");
  vTaskDelay(pdMS_TO_TICKS(500));
  esp_restart();
  return ESP_OK;
}

// A new build confirms itself once it's on the network, so it can always be updated
// again; one that doesn't get there in time restarts into the previous build.
static void confirm_task(void *arg) {
  for (int s = 0; s < OTA_CONFIRM_SECONDS; s++) {
    if (net_connected()) {
      esp_ota_mark_app_valid_cancel_rollback();
      ESP_LOGI(TAG, "new build confirmed");
      vTaskDelete(NULL);
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
  ESP_LOGE(TAG, "not on the network after %d s, going back to the previous build", OTA_CONFIRM_SECONDS);
  esp_restart();
}

void ota_start(void) {
  esp_ota_img_states_t state;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
      state == ESP_OTA_IMG_PENDING_VERIFY) {
    xTaskCreate(confirm_task, "ota_confirm", 3072, NULL, 3, NULL);
  }

  httpd_handle_t server;
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.recv_wait_timeout = 15;
  config.max_uri_handlers = 20; // 16 registered: /diag, /ota, web.cpp's 13, /camera.jpg
  if (httpd_start(&server, &config) != ESP_OK) {
    ESP_LOGE(TAG, "web server didn't start");
    return;
  }
  httpd_uri_t status = {.uri = "/diag", .method = HTTP_GET, .handler = status_get};
  httpd_uri_t update = {.uri = "/ota", .method = HTTP_POST, .handler = ota_post};
  httpd_register_uri_handler(server, &status);
  httpd_register_uri_handler(server, &update);
  web_register(server);
  camera_register(server);
}
