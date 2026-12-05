#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "display.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "lvgl.h"
#include "machine_link.h"
#include "net.h"
#include "nvs.h"
#include "open_beans.h"
#include "secrets.h"
#include "ui.h"

// POSIX time zone of the kitchen, for the clock. Override in secrets.h if needed.
#ifndef TIMEZONE
#define TIMEZONE "CET-1CEST,M3.5.0,M10.5.0/3"
#endif

static const char *TAG = "app";

// All of this is touched only with the display locked: from LVGL's callbacks and
// timer, or from the network tasks after display_lock().
static ui_model_t model;
static open_beans_list_t beans;
static int picked_id = -1; // Open Beans ids, so the pick survives reordering and restarts
static int recipe_id = -1;
static enum { ON_READY, ON_PICKER, ON_EDITOR } showing;

static int find_bean(int id) {
  for (int i = 0; i < beans.count; i++) {
    if (beans.bean_ids[i] == id) return i;
  }
  return -1;
}

static void store_pick(void) {
  nvs_handle_t nvs;
  if (nvs_open("app", NVS_READWRITE, &nvs) != ESP_OK) return;
  nvs_set_i32(nvs, "bean", picked_id);
  nvs_set_i32(nvs, "recipe", recipe_id);
  nvs_commit(nvs);
  nvs_close(nvs);
}

static void load_pick(void) {
  nvs_handle_t nvs;
  if (nvs_open("app", NVS_READONLY, &nvs) != ESP_OK) return;
  int32_t value;
  if (nvs_get_i32(nvs, "bean", &value) == ESP_OK) picked_id = value;
  if (nvs_get_i32(nvs, "recipe", &value) == ESP_OK) recipe_id = value;
  nvs_close(nvs);
}

/** Puts the picked bean and recipe into the model, as far as the list still has them. */
static void apply_pick(void) {
  int b = find_bean(picked_id);
  model.has_bean = b >= 0;
  if (b < 0) {
    memset(&model.bean, 0, sizeof(model.bean));
    model.recipe = 0;
    return;
  }
  model.bean = beans.beans[b];
  model.recipe = 0;
  for (int i = 0; i < model.bean.recipe_count; i++) {
    if (beans.recipe_ids[b][i] == recipe_id) model.recipe = i;
  }
  recipe_id = model.bean.recipe_count ? beans.recipe_ids[b][model.recipe] : -1;
}

static void synced_text(char *text, size_t size) {
  if (beans.synced_us < 0) {
    snprintf(text, size, "%s", beans.failing ? "Open Beans isn't reachable" : "Loading from Open Beans\xE2\x80\xA6");
    return;
  }
  int minutes = (int)((esp_timer_get_time() - beans.synced_us) / 60000000);
  if (beans.failing) {
    snprintf(text, size, "Offline, synced %d min ago", minutes);
  } else if (minutes == 0) {
    snprintf(text, size, "Synced just now");
  } else {
    snprintf(text, size, "Synced %d min ago", minutes);
  }
}

static void show_ready(void) {
  model.wifi = net_connected();
  showing = ON_READY;
  ui_show_ready(&model);
}

static void show_picker(void) {
  char synced[48];
  synced_text(synced, sizeof(synced));
  showing = ON_PICKER;
  ui_show_picker(beans.beans, beans.count, find_bean(picked_id), synced);
}

static void on_nav(ui_nav_t target) {
  switch (target) {
  case UI_NAV_PICKER:
    open_beans_refresh();
    show_picker();
    break;
  case UI_NAV_EDITOR:
    if (model.has_bean && model.bean.recipe_count > 0) {
      showing = ON_EDITOR;
      ui_show_editor(&model);
    } else {
      show_ready();
    }
    break;
  default:
    show_ready();
    break;
  }
}

static void on_bean(uint8_t index) {
  if (index < beans.count) {
    picked_id = beans.bean_ids[index];
    recipe_id = beans.beans[index].recipe_count ? beans.recipe_ids[index][0] : -1;
    apply_pick();
    store_pick();
  }
  show_ready();
}

static void on_recipe(uint8_t index) {
  int b = find_bean(picked_id);
  if (b >= 0 && index < beans.beans[b].recipe_count) {
    recipe_id = beans.recipe_ids[b][index];
    apply_pick();
    store_pick();
  }
  show_ready();
}

/** Puts a recipe as Open Beans stored it into the list and the model. */
static void take_stored(int id, const ui_recipe_t *stored) {
  for (int b = 0; b < beans.count; b++) {
    for (int i = 0; i < beans.beans[b].recipe_count; i++) {
      if (beans.recipe_ids[b][i] == id) beans.beans[b].recipes[i] = *stored;
    }
  }
  apply_pick();
}

// from the save task
static void editor_saved(bool ok, int id, const ui_recipe_t *stored) {
  display_lock();
  if (ok) take_stored(id, stored);
  if (showing == ON_EDITOR) ui_editor_set_state(ok ? UI_SAVE_IDLE : UI_SAVE_FAILED);
  display_unlock();
}

// from the save task
static void grind_saved(bool ok, int id, const ui_recipe_t *stored) {
  display_lock();
  if (ok) take_stored(id, stored);
  else ESP_LOGW(TAG, "grind suggestion not saved, the next sync shows the stored value");
  if (showing == ON_READY) show_ready();
  display_unlock();
}

static void on_save(const ui_recipe_t *edited) {
  if (recipe_id < 0 || !open_beans_save(recipe_id, edited, editor_saved)) ui_editor_set_state(UI_SAVE_FAILED);
}

static void on_grind(float grind) {
  if (model.has_bean && recipe_id >= 0) {
    ui_recipe_t changed = model.bean.recipes[model.recipe];
    changed.grind = grind;
    if (open_beans_save(recipe_id, &changed, grind_saved)) {
      model.bean.recipes[model.recipe].grind = grind; // shown at once, confirmed by the answer
    }
  }
  show_ready();
}

// from the fetch task
static void beans_changed(void) {
  static open_beans_list_t fresh; // too big for the fetch task's stack
  open_beans_get(&fresh);
  display_lock();
  bool same_bags = fresh.count == beans.count && memcmp(fresh.beans, beans.beans, sizeof(beans.beans)) == 0 &&
                   memcmp(fresh.bean_ids, beans.bean_ids, sizeof(beans.bean_ids)) == 0;
  beans = fresh;
  apply_pick();
  if (showing == ON_READY) show_ready();
  if (showing == ON_PICKER && !same_bags) show_picker(); // not on every sync: it would reset the scrolling
  display_unlock();
}

// once a second: WiFi symbol, machine temperatures, clock
static void tick(lv_timer_t *timer) {
  bool changed = model.wifi != net_connected();

  int hx, steam;
  bool heating;
  if (machine_latest(&hx, &steam, &heating) &&
      (hx != model.hx_temp || steam != model.steam_temp || heating != model.heating)) {
    model.hx_temp = hx;
    model.steam_temp = steam;
    model.heating = heating;
    changed = true;
  }

  time_t now = time(NULL);
  struct tm local;
  localtime_r(&now, &local);
  if (local.tm_year + 1900 >= 2025 && (local.tm_hour != model.hour || local.tm_min != model.minute)) {
    model.hour = local.tm_hour;
    model.minute = local.tm_min;
    changed = true;
  }

  if (showing == ON_READY && changed) show_ready();
}

void app_start(void) {
  // machine values the firmware doesn't measure yet
  model.status = UI_STATUS_READY;
  model.heating = true;
  model.hx_temp = 93;
  model.steam_temp = 124;
  model.brew_min = 93;
  model.brew_max = 94;
  model.hour = -1; // no clock until the time comes from the network
  beans.synced_us = -1;

  load_pick();
  apply_pick();
  ui_set_nav_cb(on_nav);
  ui_set_bean_cb(on_bean);
  ui_set_recipe_cb(on_recipe);
  ui_set_grind_cb(on_grind);
  ui_set_save_cb(on_save);
  show_ready();
  lv_timer_create(tick, 1000, NULL);
}

void app_start_network(void) {
  setenv("TZ", TIMEZONE, 1);
  tzset();
  esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
  esp_netif_sntp_init(&sntp);
  open_beans_start(beans_changed);
}
