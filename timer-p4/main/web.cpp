// The ESP8266 timer's web page on the display, with the same API, so the page in
// ../timer/web.h works unchanged:
//
//   GET  /                 the page: status, temperature chart, recent shots, settings
//   GET  /api/status       JSON, polled every second
//   GET  /api/history      JSON, the last hour's temperatures and the recent shots
//   POST /api/shot-count   count=<n>&password=<OTA_PASSWORD>
//   POST /api/brew-range   min=<°C>&max=<°C>&password=<OTA_PASSWORD>

#include "web_server.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" {
#include "display.h" // plain C
}
#include "esp_http_server.h"
#include "secrets.h"
#include "timer_logic.h"

#define PROGMEM
#include "../../timer/web.h" // WEB_PAGE

static bool same_secret(const char *a, const char *b) {
  size_t la = strlen(a), lb = strlen(b);
  unsigned char diff = la != lb;
  for (size_t i = 0; i < la; i++) diff |= (unsigned char)a[i] ^ (unsigned char)(i < lb ? b[i] : 0);
  return diff == 0;
}

static esp_err_t send_text(httpd_req_t *req, const char *status, const char *text) {
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, "text/plain; charset=utf-8");
  return httpd_resp_sendstr(req, text);
}

static esp_err_t page_get(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  return httpd_resp_send(req, WEB_PAGE, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t status_get(httpd_req_t *req) {
  char json[640];
  display_lock(); // the timer's state lives in LVGL's task
  timer_status_json(json, sizeof(json));
  display_unlock();
  httpd_resp_set_type(req, "application/json");
  return httpd_resp_sendstr(req, json);
}

static esp_err_t history_get(httpd_req_t *req) {
  static char json[8192]; // the server handles one request at a time
  display_lock();
  timer_history_json(json, sizeof(json));
  display_unlock();
  httpd_resp_set_type(req, "application/json");
  return httpd_resp_sendstr(req, json);
}

/** Reads a small form body; false if it's too long or broke off. */
static bool read_form(httpd_req_t *req, char *body, size_t size) {
  if (req->content_len >= size) return false;
  size_t got = 0;
  while (got < req->content_len) {
    int n = httpd_req_recv(req, body + got, req->content_len - got);
    if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
    if (n <= 0) return false;
    got += n;
  }
  body[got] = '\0';
  return true;
}

/** A form field, URL-decoded; "" if it's missing. */
static void field(const char *body, const char *key, char *value, size_t size) {
  value[0] = '\0';
  char raw[96];
  if (httpd_query_key_value(body, key, raw, sizeof(raw)) != ESP_OK) return;
  size_t out = 0;
  for (const char *p = raw; *p && out < size - 1; p++) {
    if (*p == '+') {
      value[out++] = ' ';
    } else if (*p == '%' && p[1] && p[2]) {
      char hex[3] = {p[1], p[2], 0};
      value[out++] = (char)strtol(hex, NULL, 16);
      p += 2;
    } else {
      value[out++] = *p;
    }
  }
  value[out] = '\0';
}

/** A whole number from min to max, the way the ESP8266 timer checked it. */
static bool parse_number(const char *text, long min, long max, long *value) {
  if (!*text || strlen(text) > 9) return false;
  char *end;
  *value = strtol(text, &end, 10);
  return *end == '\0' && *value >= min && *value <= max;
}

static bool authorized(httpd_req_t *req, const char *body) {
  char password[96];
  field(body, "password", password, sizeof(password));
  if (same_secret(password, OTA_PASSWORD)) return true;
  send_text(req, "403 Forbidden", "Wrong password.");
  return false;
}

static esp_err_t shot_count_post(httpd_req_t *req) {
  char body[256], text[16];
  if (!read_form(req, body, sizeof(body))) return send_text(req, "400 Bad Request", "Invalid form.");
  if (!authorized(req, body)) return ESP_OK;
  field(body, "count", text, sizeof(text));
  long count;
  if (!parse_number(text, 0, 999999999, &count)) return send_text(req, "400 Bad Request", "Invalid shot count.");
  display_lock();
  timer_set_shot_count((uint32_t)count);
  display_unlock();
  char answer[48];
  snprintf(answer, sizeof(answer), "Shot count set to %ld.", count);
  return send_text(req, "200 OK", answer);
}

static esp_err_t brew_range_post(httpd_req_t *req) {
  char body[256], low_text[16], high_text[16];
  if (!read_form(req, body, sizeof(body))) return send_text(req, "400 Bad Request", "Invalid form.");
  if (!authorized(req, body)) return ESP_OK;
  field(body, "min", low_text, sizeof(low_text));
  field(body, "max", high_text, sizeof(high_text));
  long low, high;
  bool ok = parse_number(low_text, TIMER_BREW_TEMP_LIMIT_MIN, TIMER_BREW_TEMP_LIMIT_MAX, &low) &&
            parse_number(high_text, TIMER_BREW_TEMP_LIMIT_MIN, TIMER_BREW_TEMP_LIMIT_MAX, &high) && low <= high;
  char answer[96];
  if (!ok) {
    snprintf(answer, sizeof(answer), "Invalid range, use %d to %d \xC2\xB0" "C with the minimum not above the maximum.",
             TIMER_BREW_TEMP_LIMIT_MIN, TIMER_BREW_TEMP_LIMIT_MAX);
    return send_text(req, "400 Bad Request", answer);
  }
  display_lock();
  timer_set_brew_range((int)low, (int)high);
  display_unlock();
  snprintf(answer, sizeof(answer), "Brew range set to %ld\xE2\x80\x93%ld \xC2\xB0" "C.", low, high);
  return send_text(req, "200 OK", answer);
}

void web_register(httpd_handle_t server) {
  static const httpd_uri_t routes[] = {
      {.uri = "/", .method = HTTP_GET, .handler = page_get, .user_ctx = NULL},
      {.uri = "/api/status", .method = HTTP_GET, .handler = status_get, .user_ctx = NULL},
      {.uri = "/api/history", .method = HTTP_GET, .handler = history_get, .user_ctx = NULL},
      {.uri = "/api/shot-count", .method = HTTP_POST, .handler = shot_count_post, .user_ctx = NULL},
      {.uri = "/api/brew-range", .method = HTTP_POST, .handler = brew_range_post, .user_ctx = NULL},
  };
  for (const httpd_uri_t &route : routes) httpd_register_uri_handler(server, &route);
}
