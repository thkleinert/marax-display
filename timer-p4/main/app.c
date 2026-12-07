#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "bean_source.h"
#include "camera.h"
#include "display.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "lvgl.h"
#include "board.h"
#include "timer_logic.h"
#include "net.h"
#include "nvs.h"
#include "posix_tz.h"
#include "secrets.h"
#include "ui.h"
#include "ui_widget.h"

// POSIX time zone of the kitchen, for the clock, until one is set on the web page.
// Override in secrets.h if needed.
#ifndef TIMEZONE
#define TIMEZONE "CET-1CEST,M3.5.0,M10.5.0/3"
#endif

static const char *TAG = "app";

// All of this is touched only with the display locked: from LVGL's callbacks and
// timer, or from the network tasks after display_lock().
static ui_model_t model;
static bean_list_t beans;
static int picked_id = -1; // the source's ids, so the pick survives reordering and restarts
static int recipe_id = -1;
// ON_AUTO: the screen the machine's state asks for (Ready, warm-up, brewing, ...);
// the picker, the editor and the scan stay until left, or until the pump starts
static enum { ON_AUTO, ON_PICKER, ON_EDITOR, ON_SCAN } showing;
static int auto_screen = -1; // the timer_screen_t shown, -1 to draw it afresh
static bool picker_stale;    // the list or the pick changed from another task: update() draws the picker again
// the recipe the editor is open on, and its values when it opened or last saved: a change
// on the web page closes the editor rather than have its save overwrite it
static int editor_id = -1;
static ui_recipe_t editor_values;
static bool editor_saving; // its save under way: the list may bring the saved values before the answer
#define PICKER_IDLE_MS (2 * 60 * 1000) // the picker or editor goes back after this long untouched

// Scanning a new bag (Open Beans only): the camera's live picture, the photo read by Open
// Beans, the bag added. The camera runs only while the scan screen shows its picture.
static ui_scan_t scan;
static uint32_t camera_session; // the live picture's, 0 while the camera is off
static uint32_t scan_job;       // the Open Beans request waited for, 0 for none
static bean_found_t found;
static int64_t reading_since; // ms
static int added_id = -1;     // the bag just added, until the list has it
static bool pick_unsaved;     // picked from another task: saved in update(), on LVGL's task
static int64_t added_at;      // ms
#define ADDED_WAIT_MS 10000   // then Ready shows without waiting for the list any longer

// The widget on Ready's right half, as set on the web page or swiped to; -1 until then:
// the bean card, or the shots while there are no beans to pick. And the time zone.
static int widget_setting = -1;
static char tz_setting[POSIX_TZ_MAX + 1] = TIMEZONE;

static int64_t now_ms(void) {
  return esp_timer_get_time() / 1000;
}

static int find_bean(int id) {
  for (int i = 0; i < beans.count; i++) {
    if (beans.bean_ids[i] == id) return i;
  }
  return -1;
}

// each source keeps its own pick: their ids mean different bags
static const char *pick_key(bool recipe) {
  if (model.source == UI_BEANS_LOCAL) return recipe ? "lrecipe" : "lbean";
  return recipe ? "recipe" : "bean";
}

static void store_pick(void) {
  nvs_handle_t nvs;
  if (nvs_open("app", NVS_READWRITE, &nvs) != ESP_OK) return;
  nvs_set_i32(nvs, pick_key(false), picked_id);
  nvs_set_i32(nvs, pick_key(true), recipe_id);
  nvs_commit(nvs);
  nvs_close(nvs);
}

static void load_pick(void) {
  nvs_handle_t nvs;
  if (nvs_open("app", NVS_READONLY, &nvs) != ESP_OK) return;
  int32_t value;
  if (nvs_get_i32(nvs, pick_key(false), &value) == ESP_OK) picked_id = value;
  if (nvs_get_i32(nvs, pick_key(true), &value) == ESP_OK) recipe_id = value;
  nvs_close(nvs);
}

static void load_settings(void) {
  nvs_handle_t nvs;
  if (nvs_open("app", NVS_READONLY, &nvs) != ESP_OK) return;
  int32_t value;
  if (nvs_get_i32(nvs, "widget", &value) == ESP_OK && value >= 0 && value < UI_WIDGET_COUNT) widget_setting = value;
  char tz[sizeof(tz_setting)];
  size_t size = sizeof(tz);
  if (nvs_get_str(nvs, "tz", tz, &size) == ESP_OK && posix_tz_valid(tz)) snprintf(tz_setting, sizeof(tz_setting), "%s", tz);
  nvs_close(nvs);
}

/** Stores a setting, or erases it for the default: an int, or a string if text isn't NULL. */
static bool store_setting(const char *key, int32_t value, const char *text, bool is_default) {
  nvs_handle_t nvs;
  if (nvs_open("app", NVS_READWRITE, &nvs) != ESP_OK) return false;
  esp_err_t err = is_default ? nvs_erase_key(nvs, key) : text ? nvs_set_str(nvs, key, text) : nvs_set_i32(nvs, key, value);
  if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK; // the default already
  if (err == ESP_OK) err = nvs_commit(nvs);
  nvs_close(nvs);
  return err == ESP_OK;
}

/** The widget Ready shows: the one set, else the bean card, or the shots without beans. */
static ui_widget_id_t current_widget(void) {
  if (widget_setting >= 0) return (ui_widget_id_t)widget_setting;
  return model.beans ? UI_WIDGET_BEAN : UI_WIDGET_SHOTS;
}

static void apply_timezone(void) {
  setenv("TZ", tz_setting, 1);
  tzset();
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

static void show_ready(void) {
  model.wifi = net_connected();
  showing = ON_AUTO;
  auto_screen = TIMER_READY;
  ui_show_ready(&model);
}

/** Draws the automatic screen again at the next update, e.g. after the list changed. */
static void redraw(void) {
  auto_screen = -1;
}

static void show_picker(void) {
  char synced[48];
  picker_stale = false;
  bean_source_sync_text(synced, sizeof(synced));
  showing = ON_PICKER;
  ui_show_picker(&model, beans.beans, beans.count, find_bean(picked_id), synced);
}

static void camera_event(const camera_event_t *event);

/** Shows the scan screen with the camera starting. */
static void start_camera(void) {
  memset(&scan, 0, sizeof(scan));
  scan.state = UI_SCAN_STARTING;
  camera_session = camera_preview_start(camera_event);
  showing = ON_SCAN;
  ui_show_scan(&scan);
}

/** The camera off and the request dropped: every way off the scan screen comes through here. */
static void stop_scan(void) {
  camera_preview_stop();
  camera_session = 0;
  bean_source_scan_cancel();
  scan_job = 0;
  added_id = -1;
}

static void show_scan_error(const char *title, const char *message) {
  scan.state = UI_SCAN_ERROR;
  snprintf(scan.title, sizeof(scan.title), "%s", title);
  snprintf(scan.message, sizeof(scan.message), "%s", message);
  ui_show_scan(&scan);
  lv_display_trigger_activity(NULL); // the idle time counts from here
}

/** The bag is added and picked: on to Ready. */
static void finish_add(void) {
  stop_scan();
  show_ready();
}

// from the scan task
static void scanned(uint32_t job, bool ok, const bean_found_t *result, const char *title, const char *message) {
  display_lock();
  if (showing == ON_SCAN && job == scan_job && scan.state == UI_SCAN_READING) {
    scan_job = 0;
    if (ok) {
      found = *result;
      scan.state = UI_SCAN_RESULT;
      snprintf(scan.brand, sizeof(scan.brand), "%s", found.brand);
      snprintf(scan.name, sizeof(scan.name), "%s", found.name);
      scan.shop_photo = found.shop_image_url[0] != '\0';
      scan.message[0] = '\0';
      ui_show_scan(&scan);
      lv_display_trigger_activity(NULL);
    } else {
      show_scan_error(title, message);
    }
  }
  display_unlock();
}

// from the add task, also when the scan screen was left meanwhile
static void added(uint32_t job, bool ok, int bean_id, const char *message) {
  display_lock();
  bool waiting = showing == ON_SCAN && job == scan_job && scan.state == UI_SCAN_ADDING;
  if (ok) {
    // picked as if tapped on the picker; the list brings its recipes (none yet) and photo
    picked_id = bean_id;
    recipe_id = -1;
    pick_unsaved = true;
    apply_pick();
    bean_source_refresh();
    ESP_LOGI(TAG, "bag %d added and picked", bean_id);
    if (waiting) {
      added_id = bean_id;
      added_at = now_ms();
      if (find_bean(bean_id) >= 0) finish_add();
    }
  } else if (waiting) {
    scan_job = 0;
    scan.state = UI_SCAN_RESULT;
    snprintf(scan.message, sizeof(scan.message), "%s", message);
    ui_show_scan(&scan);
    lv_display_trigger_activity(NULL);
  }
  display_unlock();
}

// from the camera task
static void camera_event(const camera_event_t *event) {
  display_lock();
  bool current = showing == ON_SCAN && camera_session != 0 && event->session == camera_session;
  switch (event->kind) {
  case CAMERA_FRAME:
    if (current && (scan.state == UI_SCAN_STARTING || scan.state == UI_SCAN_PREVIEW)) {
      scan.image = event->image;
      if (scan.state == UI_SCAN_STARTING) {
        scan.state = UI_SCAN_PREVIEW;
        ui_show_scan(&scan);
      } else {
        ui_scan_set_image(event->image);
      }
    }
    break;
  case CAMERA_PHOTO:
    if (current && scan.state == UI_SCAN_TAKING) {
      camera_session = 0; // the camera stopped itself
      scan.state = UI_SCAN_READING;
      scan.image = event->image;
      scan.elapsed = 0;
      reading_since = now_ms();
      scan_job = bean_source_scan(event->jpeg, event->jpeg_size, scanned); // takes the JPEG over
      if (scan_job) {
        ui_show_scan(&scan);
      } else {
        show_scan_error("The scan didn't start", "Not enough memory, try again.");
      }
    } else {
      free(event->jpeg);
    }
    break;
  case CAMERA_FAILED:
    if (current) {
      camera_session = 0;
      scan.image = NULL;
      show_scan_error("The camera didn't work", event->error);
    }
    break;
  }
  display_unlock();
}

static void on_scan(ui_scan_action_t action) {
  switch (action) {
  case UI_SCAN_TAKE:
    scan.state = UI_SCAN_TAKING;
    camera_take_photo(camera_session);
    break;
  case UI_SCAN_ADD:
    scan.state = UI_SCAN_ADDING;
    scan.message[0] = '\0';
    scan_job = bean_source_add(&found, added);
    if (!scan_job) {
      scan.state = UI_SCAN_RESULT;
      snprintf(scan.message, sizeof(scan.message), "Not enough memory, try again.");
      ui_show_scan(&scan);
    }
    break;
  case UI_SCAN_RETAKE:
    bean_source_scan_cancel();
    scan_job = 0;
    start_camera();
    break;
  case UI_SCAN_CANCEL:
    stop_scan();
    show_picker();
    break;
  }
}

/** Every 100 ms on the scan screen: the time spent reading, the wait for the added bag. */
static void update_scan(void) {
  if (scan.state == UI_SCAN_READING) {
    uint32_t elapsed = (uint32_t)((now_ms() - reading_since) / 1000);
    if (elapsed != scan.elapsed) {
      scan.elapsed = elapsed;
      ui_show_scan(&scan);
    }
  } else if (scan.state == UI_SCAN_ADDING && added_id >= 0 &&
             (find_bean(added_id) >= 0 || now_ms() - added_at > ADDED_WAIT_MS)) {
    finish_add(); // in the list, or it didn't bring it (yet): Ready shows it once it does
  }
}

static void on_nav(ui_nav_t target) {
  // without beans the screens offer no picker, only Open Beans scans; a stray tap stays on Ready
  if (!model.beans && (target == UI_NAV_PICKER || target == UI_NAV_SCAN)) target = UI_NAV_BACK;
  if (target == UI_NAV_SCAN && !bean_source_can_scan()) target = UI_NAV_BACK;
  switch (target) {
  case UI_NAV_SCAN:
    start_camera();
    break;
  case UI_NAV_PICKER:
    timer_dismiss_shot();
    bean_source_refresh();
    show_picker();
    break;
  case UI_NAV_EDITOR:
    if (model.has_bean && model.bean.recipe_count > 0) {
      timer_dismiss_shot();
      showing = ON_EDITOR;
      editor_id = recipe_id;
      editor_values = beans.beans[find_bean(picked_id)].recipes[model.recipe]; // as listed, not a grind shown early
      editor_saving = false;
      ui_show_editor(&model);
    } else {
      show_ready();
    }
    break;
  default: // back, cancel, a tap on the screensaver
    if (showing == ON_SCAN) stop_scan();
    showing = ON_AUTO;
    redraw();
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

// a swipe over the widget on Ready; the bean card is skipped while it would have nothing to show
static void on_widget(ui_widget_id_t next) {
  int step = ((int)next - (int)model.widget + UI_WIDGET_COUNT) % UI_WIDGET_COUNT == 1 ? 1 : UI_WIDGET_COUNT - 1;
  if (next == UI_WIDGET_BEAN && !model.beans) next = (ui_widget_id_t)((next + step) % UI_WIDGET_COUNT);
  widget_setting = next;
  store_setting("widget", widget_setting, NULL, false);
  redraw();
}

/** Puts a recipe as the source stored it into the list and the model. */
static void take_stored(int id, const ui_recipe_t *stored) {
  if (id == editor_id) editor_values = *stored; // the editor's own save isn't a change from elsewhere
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
  if (id == editor_id) editor_saving = false;
  if (showing == ON_EDITOR && id == editor_id) ui_editor_set_state(ok ? UI_SAVE_IDLE : UI_SAVE_FAILED);
  display_unlock();
}

// from the save task
static void grind_saved(bool ok, int id, const ui_recipe_t *stored) {
  display_lock();
  if (ok) take_stored(id, stored);
  else ESP_LOGW(TAG, "grind suggestion not saved, the next sync shows the stored value");
  if (showing == ON_AUTO) redraw();
  display_unlock();
}

static void on_save(const ui_recipe_t *edited) {
  // the recipe the editor opened on, even if the pick moved since
  if (editor_id >= 0 && bean_source_save(editor_id, edited, editor_saved)) {
    editor_saving = true;
  } else {
    ui_editor_set_state(UI_SAVE_FAILED);
  }
}

static void on_grind(float grind) {
  timer_dismiss_shot();
  if (model.has_bean && recipe_id >= 0) {
    ui_recipe_t changed = model.bean.recipes[model.recipe];
    changed.grind = grind;
    if (bean_source_save(recipe_id, &changed, grind_saved)) {
      model.bean.recipes[model.recipe].grind = grind; // shown at once, confirmed by the answer
    }
  }
  show_ready();
}

/** Whether the editor's recipe is still in the list with the values it opened with (or saved). */
static bool editor_current(void) {
  for (int b = 0; b < beans.count; b++) {
    for (int i = 0; i < beans.beans[b].recipe_count; i++) {
      if (beans.recipe_ids[b][i] != editor_id) continue;
      const ui_recipe_t *r = &beans.beans[b].recipes[i];
      if (editor_saving) return true;
      return strcmp(r->name, editor_values.name) == 0 && r->dose == editor_values.dose &&
             r->yield == editor_values.yield && r->grind == editor_values.grind && r->time == editor_values.time;
    }
  }
  return false;
}

// from the source's task: the screens are drawn again on LVGL's task, by update()
static void beans_changed(void) {
  static bean_list_t fresh; // too big for the fetch task's stack
  bean_source_get(&fresh);
  display_lock();
  bool same_bags = fresh.count == beans.count && memcmp(fresh.beans, beans.beans, sizeof(beans.beans)) == 0 &&
                   memcmp(fresh.bean_ids, beans.bean_ids, sizeof(beans.bean_ids)) == 0;
  beans = fresh;
  apply_pick();
  bool had_beans = model.beans;
  model.beans = model.source == UI_BEANS_OPEN_BEANS || beans.count > 0;
  // the last bag deleted on the web page: off the picker
  if (model.source == UI_BEANS_LOCAL && had_beans && !model.beans && showing == ON_PICKER) showing = ON_AUTO;
  // the editor's recipe deleted or changed elsewhere: off the editor, its edits dropped
  if (showing == ON_EDITOR && !editor_current()) {
    ESP_LOGI(TAG, "recipe %d changed elsewhere, editor closed", editor_id);
    showing = ON_AUTO;
  }
  if (showing == ON_AUTO) redraw();
  if (showing == ON_PICKER && !same_bags) picker_stale = true; // not on every sync: it would reset the scrolling
  // the bag just added: update_scan() goes on to Ready once the list has it
  display_unlock();
}

// the BOOT button cycles the brightness; the screensaver dims relative to it
static const int BRIGHTNESS[] = {100, 60, 30};
#define BRIGHTNESS_LEVELS (int)(sizeof(BRIGHTNESS) / sizeof(BRIGHTNESS[0]))
static int brightness; // index into BRIGHTNESS

static void load_brightness(void) {
  nvs_handle_t nvs;
  if (nvs_open("app", NVS_READONLY, &nvs) != ESP_OK) return;
  int32_t value;
  if (nvs_get_i32(nvs, "bright", &value) == ESP_OK && value >= 0 && value < BRIGHTNESS_LEVELS) brightness = value;
  nvs_close(nvs);
}

static void store_brightness(void) {
  nvs_handle_t nvs;
  if (nvs_open("app", NVS_READWRITE, &nvs) != ESP_OK) return;
  nvs_set_i32(nvs, "bright", brightness);
  nvs_commit(nvs);
  nvs_close(nvs);
}

/** A press wakes a dimmed or dark display; on a lit one it steps to the next brightness. */
static void check_button(timer_screen_t screen) {
  static uint32_t seen;
  uint32_t presses = board_button_presses();
  if (presses == seen) return;
  seen = presses;
  if (screen == TIMER_READY || screen == TIMER_WARMUP || screen == TIMER_OUT_OF_RANGE ||
      screen == TIMER_BREWING || screen == TIMER_SHOT_DONE) {
    brightness = (brightness + 1) % BRIGHTNESS_LEVELS;
    store_brightness();
  }
  lv_display_trigger_activity(NULL); // counts like a tap
}

static void set_backlight(int percent) {
  static int now = -1;
  if (percent != now) board_backlight(percent);
  now = percent;
}

static bool update_clock(void) {
  time_t now = time(NULL);
  struct tm local;
  localtime_r(&now, &local);
  if (local.tm_year + 1900 < 2025) {
    bool was_known = model.hour >= 0;
    model.hour = -1; // a time zone that made it unknown, or a clock set back
    return was_known;
  }
  if (local.tm_hour == model.hour && local.tm_min == model.minute && local.tm_mday == model.day) return false;
  model.hour = local.tm_hour;
  model.minute = local.tm_min;
  model.year = local.tm_year + 1900;
  model.month = (uint8_t)(local.tm_mon + 1);
  model.day = (uint8_t)local.tm_mday;
  model.weekday = (uint8_t)local.tm_wday;
  return true;
}

// every 100 ms: the machine's state decides the screen, see timer_logic.h
static void update(lv_timer_t *timer) {
  static timer_screen_t screen = TIMER_READY;
  check_button(screen);
  if (pick_unsaved) {
    pick_unsaved = false;
    store_pick();
  }
  uint32_t inactive = lv_display_get_inactive_time(NULL);
  screen = timer_update(&model, inactive);
  bool changed = update_clock();
  ui_widget_id_t widget = current_widget();
  changed |= widget != model.widget;
  model.widget = widget;
  changed |= model.wifi != net_connected();
  model.wifi = net_connected();
  int lit = BRIGHTNESS[brightness];
  set_backlight(screen == TIMER_OFF ? 0 : screen == TIMER_SCREENSAVER ? (lit * 3 + 4) / 8 : lit);

  if (showing != ON_AUTO) {
    if (showing == ON_SCAN) update_scan();
    if (showing == ON_PICKER && picker_stale) show_picker();
    // waiting for Open Beans isn't idling: those requests end on their own
    bool waiting = showing == ON_SCAN && (scan.state == UI_SCAN_READING || scan.state == UI_SCAN_ADDING);
    if (screen != TIMER_BREWING && (waiting || inactive < PICKER_IDLE_MS)) return;
    if (showing == ON_SCAN) stop_scan(); // the camera off before anything else shows
    showing = ON_AUTO; // the pump started, or nobody touched it for a while
    auto_screen = -1;
  }
  static int64_t drawn_at;
  int64_t now = esp_timer_get_time() / 1000;
  // brewing counts up live; the others change at most once a second
  bool due = screen != auto_screen || changed || screen == TIMER_BREWING || now - drawn_at >= 1000;
  if (!due) return;
  drawn_at = now;
  auto_screen = screen;
  switch (screen) {
  case TIMER_WARMUP: ui_show_warmup(&model); break;
  case TIMER_OUT_OF_RANGE: ui_show_out_of_range(&model); break;
  case TIMER_BREWING: ui_show_brewing(&model); break;
  case TIMER_SHOT_DONE: ui_show_shot_done(&model); break;
  case TIMER_SCREENSAVER: ui_show_screensaver(&model); break;
  default: ui_show_ready(&model); break; // TIMER_OFF too: the backlight is off
  }
}

bool app_pick(int bean_id, int recipe) {
  display_lock();
  int b = find_bean(bean_id);
  bool ok = b >= 0;
  if (ok && recipe >= 0) {
    ok = false;
    for (int i = 0; i < beans.beans[b].recipe_count; i++) ok |= beans.recipe_ids[b][i] == recipe;
  }
  if (ok) {
    picked_id = bean_id;
    recipe_id = recipe >= 0 ? recipe : beans.beans[b].recipe_count ? beans.recipe_ids[b][0] : -1;
    apply_pick();
    pick_unsaved = true; // stored and drawn by update(), on LVGL's task
    if (showing == ON_PICKER) picker_stale = true;
    if (showing == ON_EDITOR) showing = ON_AUTO; // it was editing another recipe
    if (showing == ON_AUTO) redraw();
  }
  display_unlock();
  return ok;
}

void app_get_pick(int *bean_id, int *recipe) {
  display_lock();
  bool picked = find_bean(picked_id) >= 0;
  *bean_id = picked ? picked_id : -1;
  *recipe = picked ? recipe_id : -1;
  display_unlock();
}

void app_start(void) {
  model.hour = -1; // no clock until the time comes from the network
  model.source = bean_source_kind();
  model.beans = model.source == UI_BEANS_OPEN_BEANS; // the local source's bags come once it has loaded them
  snprintf(model.web_address, sizeof(model.web_address), "%s.local", NET_HOSTNAME);

  load_pick();
  load_brightness();
  load_settings();
  apply_timezone(); // before the first update reads the clock
  model.widget = current_widget();
  apply_pick();
  ui_set_nav_cb(on_nav);
  ui_set_bean_cb(on_bean);
  ui_set_recipe_cb(on_recipe);
  ui_set_grind_cb(on_grind);
  ui_set_save_cb(on_save);
  ui_set_scan_cb(on_scan);
  ui_set_widget_cb(on_widget);
  timer_start();
  update(NULL);
  lv_timer_create(update, 100, NULL);
}

void app_start_network(void) {
  esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
  esp_netif_sntp_init(&sntp);
  bean_source_start(beans_changed);
}

void app_get_settings(app_settings_t *out) {
  display_lock();
  out->widget = current_widget(); // model.widget follows at the next update
  out->widget_setting = widget_setting;
  snprintf(out->tz, sizeof(out->tz), "%s", tz_setting);
  out->hour = model.hour;
  out->minute = model.minute;
  out->year = model.year;
  out->month = model.month;
  out->day = model.day;
  display_unlock();
}

bool app_set_widget(int widget) {
  if (widget < -1 || widget >= UI_WIDGET_COUNT) return false;
  display_lock();
  widget_setting = widget;
  bool ok = store_setting("widget", widget, NULL, widget < 0);
  display_unlock(); // update() shows it
  return ok;
}

bool app_set_timezone(const char *tz) {
  bool is_default = tz[0] == '\0';
  if (!is_default && !posix_tz_valid(tz)) return false;
  display_lock(); // the clock and the day's count read the time zone on LVGL's task
  snprintf(tz_setting, sizeof(tz_setting), "%s", is_default ? TIMEZONE : tz);
  apply_timezone();
  bool ok = store_setting("tz", 0, tz_setting, is_default);
  display_unlock();
  return ok;
}

const char *app_default_timezone(void) {
  return TIMEZONE;
}
