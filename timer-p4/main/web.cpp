// The timer's web page, with the same API as the ESP8266/OLED timer had, so the page in
// web_page.h works unchanged:
//
//   GET  /                 the page: status, temperature chart, recent shots, settings
//   GET  /api/status       JSON, polled every second
//   GET  /api/history      JSON, the last hour's temperatures and the recent shots
//   POST /api/shot-count   count=<n>&password=<OTA_PASSWORD>
//   POST /api/brew-range   [min=<°C>&max=<°C>][&steam_min=<°C, 0 or empty: off>]&password=<OTA_PASSWORD>
//
// and the display's own settings (app.h):
//
//   GET  /api/settings     JSON, the widget on Ready and the time zone
//   POST /api/settings     [widget=auto|bean|shots|clock][&timezone=<POSIX TZ>]&password=<OTA_PASSWORD>
//
// and the beans (bean_source.h): the list and the pick with either source, the changes
// only for the beans stored on the display (local_source.h), each with password=<OTA_PASSWORD>:
//
//   GET  /api/beans               JSON, the bags, their recipes and what's picked
//   POST /api/beans               [id=<bag>&]roaster=<text>&name=<text>  adds a bag, or renames it
//   POST /api/beans/delete        id=<bag>
//   POST /api/beans/pick          bean=<bag>[&recipe=<recipe>]
//   POST /api/recipes             bean=<bag>|id=<recipe>&name=&dose=&yield=&grind=&time=  adds or changes one
//   POST /api/recipes/delete      id=<recipe>

#include "web_server.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" {
#include "app.h" // plain C
#include "bean_source.h"
#include "display.h"
#include "local_source.h"
}
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "secrets.h"
#include "posix_tz.h"
#include "timer_logic.h"
#include "ui_widget.h"

#include "web_page.h" // WEB_PAGE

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

/**
 * A form field, URL-decoded; "" if it's missing. False if it doesn't fit, or holds a NUL
 * (%00) or a % without two hex digits after it: then value is (the start of) the field as
 * sent, not decoded, so it's no valid number either and isn't taken for a missing one.
 */
static bool field(const char *body, const char *key, char *value, size_t size) {
  value[0] = '\0';
  auto as_sent = [&](const char *raw) {
    size_t n = strnlen(raw, size - 1);
    memcpy(value, raw, n);
    value[n] = '\0';
    return false;
  };
  char raw[256];
  esp_err_t err = httpd_query_key_value(body, key, raw, sizeof(raw));
  if (err == ESP_ERR_HTTPD_RESULT_TRUNC) {
    return as_sent(raw);
  }
  if (err != ESP_OK) return true;
  size_t out = 0;
  for (const char *p = raw; *p; p++) {
    char c = *p;
    if (c == '+') {
      c = ' ';
    } else if (c == '%') {
      bool hex = isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2]); // stops at the end
      char digits[3] = {hex ? p[1] : '0', hex ? p[2] : '0', 0};
      c = (char)strtol(digits, NULL, 16);
      p += 2;
    }
    if (c == '\0' || out == size - 1) { // an invalid escape or %00, or too long
      return as_sent(raw);
    }
    value[out++] = c;
  }
  value[out] = '\0';
  return true;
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

/** Whether the form has the field at all, even empty. */
static bool has_field(const char *body, const char *key) {
  char probe[2];
  return httpd_query_key_value(body, key, probe, sizeof(probe)) != ESP_ERR_NOT_FOUND;
}

static esp_err_t brew_range_post(httpd_req_t *req) {
  char body[256], low_text[16], high_text[16], steam_text[16];
  if (!read_form(req, body, sizeof(body))) return send_text(req, "400 Bad Request", "Invalid form.");
  if (!authorized(req, body)) return ESP_OK;
  bool set_range = has_field(body, "min") || has_field(body, "max"), set_steam = has_field(body, "steam_min");
  if (!set_range && !set_steam) return send_text(req, "400 Bad Request", "Nothing to set: send min and max, or steam_min.");
  char answer[128];
  long low = 0, high = 0, steam = 0;
  if (set_range) {
    field(body, "min", low_text, sizeof(low_text));
    field(body, "max", high_text, sizeof(high_text));
    bool ok = parse_number(low_text, TIMER_BREW_TEMP_LIMIT_MIN, TIMER_BREW_TEMP_LIMIT_MAX, &low) &&
              parse_number(high_text, TIMER_BREW_TEMP_LIMIT_MIN, TIMER_BREW_TEMP_LIMIT_MAX, &high) && low <= high;
    if (!ok) {
      snprintf(answer, sizeof(answer),
               "Invalid range, use %d to %d \xC2\xB0" "C with the minimum not above the maximum.",
               TIMER_BREW_TEMP_LIMIT_MIN, TIMER_BREW_TEMP_LIMIT_MAX);
      return send_text(req, "400 Bad Request", answer);
    }
  }
  if (set_steam) {
    // empty or 0 turns it off
    field(body, "steam_min", steam_text, sizeof(steam_text));
    bool ok = !steam_text[0] || (parse_number(steam_text, 0, TIMER_STEAM_MIN_LIMIT_MAX, &steam) &&
                                 (steam == 0 || steam >= TIMER_STEAM_MIN_LIMIT_MIN));
    if (!ok) {
      snprintf(answer, sizeof(answer), "Invalid steam minimum, use %d to %d \xC2\xB0" "C, or 0 for off.",
               TIMER_STEAM_MIN_LIMIT_MIN, TIMER_STEAM_MIN_LIMIT_MAX);
      return send_text(req, "400 Bad Request", answer);
    }
  }
  display_lock();
  if (set_range) timer_set_brew_range((int)low, (int)high);
  if (set_steam) timer_set_steam_min((int)steam);
  display_unlock();
  char range[48] = "", steam_answer[48] = "";
  if (set_range) snprintf(range, sizeof(range), "Brew range set to %ld\xE2\x80\x93%ld \xC2\xB0" "C.", low, high);
  if (set_steam && steam) snprintf(steam_answer, sizeof(steam_answer), "Steam minimum set to %ld \xC2\xB0" "C.", steam);
  if (set_steam && !steam) snprintf(steam_answer, sizeof(steam_answer), "Steam minimum off.");
  snprintf(answer, sizeof(answer), "%s%s%s", range, set_range && set_steam ? " " : "", steam_answer);
  return send_text(req, "200 OK", answer);
}

// ---- the display's settings ----

/** text as a JSON string, quotes included; the time zone is the only text and has no controls. */
static void json_string(char *out, size_t size, const char *text) {
  size_t used = 0;
  auto put = [&](char c) {
    if (used + 1 < size) out[used++] = c;
  };
  put('"');
  for (const char *p = text; *p; p++) {
    if (*p == '"' || *p == '\\') put('\\');
    if ((unsigned char)*p >= 0x20) put(*p);
  }
  put('"');
  out[used] = '\0';
}

static esp_err_t settings_get(httpd_req_t *req) {
  app_settings_t now;
  app_get_settings(&now);
  char json[640], tz[2 * POSIX_TZ_MAX + 3], tz_default[2 * POSIX_TZ_MAX + 3], time_text[32];
  json_string(tz, sizeof(tz), now.tz);
  json_string(tz_default, sizeof(tz_default), app_default_timezone());
  if (now.hour >= 0) {
    snprintf(time_text, sizeof(time_text), "\"%04d-%02d-%02d %02d:%02d\"", now.year, now.month, now.day, now.hour,
             now.minute);
  } else {
    snprintf(time_text, sizeof(time_text), "null");
  }
  size_t used = 0;
#define ADD(...) used += snprintf(json + used, used < sizeof(json) ? sizeof(json) - used : 0, __VA_ARGS__)
  ADD("{\"widget\":\"%s\",\"widgetSetting\":\"%s\",\"widgets\":[", ui_widget_get((ui_widget_id_t)now.widget)->key,
      now.widget_setting < 0 ? "auto" : ui_widget_get((ui_widget_id_t)now.widget_setting)->key);
  for (int i = 0; i < UI_WIDGET_COUNT; i++) {
    const ui_widget_t *w = ui_widget_get((ui_widget_id_t)i);
    ADD("%s{\"key\":\"%s\",\"name\":\"%s\"}", i ? "," : "", w->key, w->name);
  }
  ADD("],\"timezone\":%s,\"timezoneDefault\":%s,\"localTime\":%s}", tz, tz_default, time_text);
#undef ADD
  if (used >= sizeof(json)) return send_text(req, "500 Internal Server Error", "The settings don't fit.");
  httpd_resp_set_type(req, "application/json");
  return httpd_resp_sendstr(req, json);
}

static esp_err_t settings_post(httpd_req_t *req) {
  char body[512], widget_text[16], tz[POSIX_TZ_MAX + 2];
  if (!read_form(req, body, sizeof(body))) return send_text(req, "400 Bad Request", "Invalid form.");
  if (!authorized(req, body)) return ESP_OK;
  bool set_widget = has_field(body, "widget"), set_tz = has_field(body, "timezone");
  if (!set_widget && !set_tz) return send_text(req, "400 Bad Request", "Nothing to set: send widget or timezone.");
  int widget = -1;
  if (set_widget) {
    field(body, "widget", widget_text, sizeof(widget_text));
    widget = strcmp(widget_text, "auto") == 0 ? -1 : ui_widget_find(widget_text);
    if (widget < 0 && strcmp(widget_text, "auto") != 0) {
      return send_text(req, "400 Bad Request", "Invalid widget, use auto, bean, shots or clock.");
    }
  }
  if (set_tz) {
    bool ok = field(body, "timezone", tz, sizeof(tz));
    // spaces around it, from pasting, aren't part of it
    char *start = tz;
    while (*start == ' ') start++;
    size_t length = strlen(start);
    while (length > 0 && start[length - 1] == ' ') start[--length] = '\0';
    memmove(tz, start, length + 1);
    if (!ok || (tz[0] && !posix_tz_valid(tz))) {
      return send_text(req, "400 Bad Request",
                       "Invalid time zone: use a POSIX TZ string like CET-1CEST,M3.5.0,M10.5.0/3, or leave it empty "
                       "for the default.");
    }
  }
  // both are checked above; both are applied even when one can't be stored
  bool widget_stored = !set_widget || app_set_widget(widget);
  bool tz_stored = !set_tz || app_set_timezone(tz);
  if (widget_stored && tz_stored) return send_text(req, "200 OK", "Saved.");
  const char *lost = !widget_stored && !tz_stored
                         ? "Set, but neither the widget nor the time zone is stored: they're lost on a restart."
                     : !widget_stored ? "Set, but the widget isn't stored: it's lost on a restart."
                                      : "Set, but the time zone isn't stored: it's lost on a restart.";
  return send_text(req, "500 Internal Server Error", lost);
}

// ---- the beans ----

static esp_err_t beans_get(httpd_req_t *req) {
  const size_t size = 24 * 1024; // twelve full bags take about 16 KB
  bean_list_t *list = (bean_list_t *)heap_caps_malloc(sizeof(bean_list_t), MALLOC_CAP_SPIRAM);
  char *json = (char *)heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
  if (!list || !json) {
    heap_caps_free(list);
    heap_caps_free(json);
    return send_text(req, "500 Internal Server Error", "Not enough memory.");
  }
  int bean, recipe;
  app_get_pick(&bean, &recipe);
  bean_source_get(list);
  size_t n = bean_source_json(list, bean, recipe, json, size);
  esp_err_t err;
  if (n >= size) {
    err = send_text(req, "500 Internal Server Error", "The list doesn't fit.");
  } else {
    httpd_resp_set_type(req, "application/json");
    err = httpd_resp_send(req, json, (ssize_t)n);
  }
  heap_caps_free(list);
  heap_caps_free(json);
  return err;
}

/** A form body for the beans routes: in PSRAM, freed when it goes out of scope. */
struct form_t {
  char *body = (char *)heap_caps_malloc(2048, MALLOC_CAP_SPIRAM);
  ~form_t() { heap_caps_free(body); }
};

/** Reads the form and checks the password; false after answering. */
static bool beans_form(httpd_req_t *req, form_t &form, bool change) {
  if (!form.body || !read_form(req, form.body, 2048)) {
    send_text(req, "400 Bad Request", "Invalid form.");
    return false;
  }
  if (!authorized(req, form.body)) return false;
  if (change && bean_source_kind() != UI_BEANS_LOCAL) {
    send_text(req, "409 Conflict", "The beans come from Open Beans, change them there.");
    return false;
  }
  return true;
}

/** An id from a form field; false if it's missing or not one. */
static bool id_field(const char *body, const char *key, int32_t *id) {
  char text[16];
  long value;
  bool ok = field(body, key, text, sizeof(text)) && parse_number(text, 1, 999999999, &value);
  *id = ok ? (int32_t)value : 0;
  return ok;
}

/** Text from a form field; one too long for any of the display's names, or not decodable, is refused. */
static bool text_field(httpd_req_t *req, const char *body, const char *key, char *value, size_t size) {
  if (field(body, key, value, size)) return true;
  send_text(req, "400 Bad Request", "A name is too long or not valid text.");
  return false;
}

/** Makes the change on the beans stored on the display and answers. */
static esp_err_t edit(httpd_req_t *req, local_edit_t change, void *arg, const char *done) {
  const char *message;
  switch (local_source_edit(change, arg, &message)) {
  case LOCAL_EDIT_DONE: return send_text(req, "200 OK", done);
  case LOCAL_EDIT_PENDING: return send_text(req, "202 Accepted", message); // made, shown shortly
  case LOCAL_EDIT_REFUSED: return send_text(req, "400 Bad Request", message);
  default: return send_text(req, "500 Internal Server Error", message);
  }
}

struct bag_edit_t {
  int32_t id; // 0 for a new bag
  char roaster[160], name[160];
};

static esp_err_t bag_post(httpd_req_t *req) {
  form_t form;
  if (!beans_form(req, form, true)) return ESP_OK;
  bag_edit_t bag = {};
  char id[16];
  field(form.body, "id", id, sizeof(id));
  if (id[0] && !id_field(form.body, "id", &bag.id)) return send_text(req, "400 Bad Request", "Invalid bag.");
  if (!text_field(req, form.body, "roaster", bag.roaster, sizeof(bag.roaster)) ||
      !text_field(req, form.body, "name", bag.name, sizeof(bag.name))) {
    return ESP_OK;
  }
  return edit(
      req,
      [](local_beans_t *lb, void *arg) {
        bag_edit_t *b = (bag_edit_t *)arg;
        return b->id ? local_beans_rename_bag(lb, b->id, b->roaster, b->name)
                     : local_beans_add_bag(lb, b->roaster, b->name, &b->id);
      },
      &bag, bag.id ? "Bag renamed." : "Bag added.");
}

static esp_err_t bag_delete_post(httpd_req_t *req) {
  form_t form;
  if (!beans_form(req, form, true)) return ESP_OK;
  int32_t id;
  if (!id_field(form.body, "id", &id)) return send_text(req, "400 Bad Request", "Invalid bag.");
  return edit(
      req, [](local_beans_t *lb, void *arg) { return local_beans_delete_bag(lb, *(int32_t *)arg); }, &id,
      "Bag deleted.");
}

static esp_err_t pick_post(httpd_req_t *req) {
  form_t form;
  if (!beans_form(req, form, false)) return ESP_OK;
  int32_t bean, recipe = -1;
  char text[16];
  if (!id_field(form.body, "bean", &bean)) return send_text(req, "400 Bad Request", "Invalid bag.");
  field(form.body, "recipe", text, sizeof(text));
  if (text[0] && !id_field(form.body, "recipe", &recipe)) return send_text(req, "400 Bad Request", "Invalid recipe.");
  if (!app_pick(bean, recipe)) return send_text(req, "400 Bad Request", "There's no such bag or recipe.");
  return send_text(req, "200 OK", "Picked on the display.");
}

struct recipe_edit_t {
  int32_t bag, id; // a new recipe for the bag, or the recipe id
  local_recipe_t values;
};

static esp_err_t recipe_post(httpd_req_t *req) {
  form_t form;
  if (!beans_form(req, form, true)) return ESP_OK;
  recipe_edit_t recipe = {};
  char text[160];
  field(form.body, "id", text, sizeof(text));
  bool update = text[0] != '\0';
  if (update ? !id_field(form.body, "id", &recipe.id) : !id_field(form.body, "bean", &recipe.bag)) {
    return send_text(req, "400 Bad Request", update ? "Invalid recipe." : "Invalid bag.");
  }
  if (!text_field(req, form.body, "name", text, sizeof(text))) return ESP_OK;
  // trimmed as local_beans.c trims it, so spaces around a name that fits don't make it too long
  const char *name = text;
  while (*name == ' ') name++;
  size_t length = strlen(name);
  while (length > 0 && name[length - 1] == ' ') length--;
  if (length >= sizeof(recipe.values.name)) return send_text(req, "400 Bad Request", "The recipe's name is too long.");
  memcpy(recipe.values.name, name, length);
  recipe.values.name[length] = '\0';
  static const char *const keys[] = {"dose", "yield", "grind", "time"};
  float values[4];
  for (int i = 0; i < 4; i++) {
    field(form.body, keys[i], text, sizeof(text));
    if (!local_beans_parse_number(text, &values[i]) || (i == 3 && values[i] != (float)(int32_t)values[i])) {
      snprintf(text, sizeof(text), "Invalid %s.", keys[i]);
      return send_text(req, "400 Bad Request", text);
    }
  }
  recipe.values.dose = values[0];
  recipe.values.yield = values[1];
  recipe.values.grind = values[2];
  recipe.values.time = (int32_t)values[3];
  return edit(
      req,
      [](local_beans_t *lb, void *arg) {
        recipe_edit_t *r = (recipe_edit_t *)arg;
        return r->id ? local_beans_update_recipe(lb, r->id, &r->values)
                     : local_beans_add_recipe(lb, r->bag, &r->values, &r->id);
      },
      &recipe, update ? "Recipe saved." : "Recipe added.");
}

static esp_err_t recipe_delete_post(httpd_req_t *req) {
  form_t form;
  if (!beans_form(req, form, true)) return ESP_OK;
  int32_t id;
  if (!id_field(form.body, "id", &id)) return send_text(req, "400 Bad Request", "Invalid recipe.");
  return edit(
      req, [](local_beans_t *lb, void *arg) { return local_beans_delete_recipe(lb, *(int32_t *)arg); }, &id,
      "Recipe deleted.");
}

void web_register(httpd_handle_t server) {
  static const httpd_uri_t routes[] = {
      {.uri = "/", .method = HTTP_GET, .handler = page_get, .user_ctx = NULL},
      {.uri = "/api/status", .method = HTTP_GET, .handler = status_get, .user_ctx = NULL},
      {.uri = "/api/history", .method = HTTP_GET, .handler = history_get, .user_ctx = NULL},
      {.uri = "/api/shot-count", .method = HTTP_POST, .handler = shot_count_post, .user_ctx = NULL},
      {.uri = "/api/brew-range", .method = HTTP_POST, .handler = brew_range_post, .user_ctx = NULL},
      {.uri = "/api/settings", .method = HTTP_GET, .handler = settings_get, .user_ctx = NULL},
      {.uri = "/api/settings", .method = HTTP_POST, .handler = settings_post, .user_ctx = NULL},
      {.uri = "/api/beans", .method = HTTP_GET, .handler = beans_get, .user_ctx = NULL},
      {.uri = "/api/beans", .method = HTTP_POST, .handler = bag_post, .user_ctx = NULL},
      {.uri = "/api/beans/delete", .method = HTTP_POST, .handler = bag_delete_post, .user_ctx = NULL},
      {.uri = "/api/beans/pick", .method = HTTP_POST, .handler = pick_post, .user_ctx = NULL},
      {.uri = "/api/recipes", .method = HTTP_POST, .handler = recipe_post, .user_ctx = NULL},
      {.uri = "/api/recipes/delete", .method = HTTP_POST, .handler = recipe_delete_post, .user_ctx = NULL},
  };
  for (const httpd_uri_t &route : routes) httpd_register_uri_handler(server, &route);
}
