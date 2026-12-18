// The display's screens, built with LVGL 9. The firmware fills a ui_model_t from the
// machine, the pump and the bean source and hands it over; the screens only draw it. The
// same code renders on the ESP32-P4 and, for screenshots, on a PC (see sim/).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UI_MAX_RECIPES 8
#define UI_MAX_BEANS 12
#define UI_RECENT_SHOTS 8
#define UI_WARMUP_SAMPLES 120

typedef enum {
  UI_STATUS_NO_DATA, // no valid machine data
  UI_STATUS_HEATING, // warming up, before the overshoot; or below the range before the warm-up is decided
  UI_STATUS_COOLING, // settling: outside the brew range or still rising once warm, or warming up after the overshoot
  UI_STATUS_READY,   // in the brew range and no longer rising
  UI_STATUS_FLUSH_FIRST, // what would be READY, but steam is below the steam minimum (set and not 0)
  UI_STATUS_PREPARING,   // flushed at FLUSH FIRST: until coffee and steam are both ready
  UI_STATUS_NO_WATER,    // the heater stays off while steam is well below its target: the tank looks empty
} ui_status_t;

/** What a recipe value may be set to, the steps of the recipe template's slider. */
typedef struct {
  float min;
  float max;
  float step;
} ui_limits_t;

/**
 * What the right half of the Ready screen shows, see ui_widget.h. The firmware picks it
 * (the setting on the web page, by default the bean card).
 */
typedef enum {
  UI_WIDGET_BEAN,  // the bean being ground and its recipes
  UI_WIDGET_SHOTS, // today's shots, the last one, the average
  UI_WIDGET_CLOCK, // time and date
  UI_WIDGET_COUNT
} ui_widget_id_t;

/** Where the bags and recipes come from, see main/bean_source.h. */
typedef enum {
  UI_BEANS_OPEN_BEANS, // Open Beans: bag photos, a sync line and scanning new bags
  UI_BEANS_LOCAL,      // stored on the display, added and named on its web page
} ui_bean_source_t;

/** One recipe, values as the display shows them (with Open Beans: grinder offset applied). */
typedef struct {
  char name[40];
  char style[24]; // the template's tag, "Espresso", "Filter", empty without one
  float dose;     // g
  float yield;    // g
  float grind;
  int time; // s
  ui_limits_t dose_limits, yield_limits, grind_limits, time_limits;
} ui_recipe_t;

typedef struct {
  char brand[48];
  char name[64];
  uint32_t bag_color; // placeholder colour until the bag photo is loaded
  const lv_image_dsc_t *photo; // the bag photo, square, NULL until loaded
  ui_recipe_t recipes[UI_MAX_RECIPES];
  uint8_t recipe_count;
} ui_bean_t;

typedef struct {
  ui_status_t status;
  bool heating; // heating element on
  int hx_temp;  // °C, coffee (heat exchanger)
  int steam_temp;
  int brew_min; // °C, brew range
  int brew_max;
  int steam_min; // °C steam needs for READY, 0: off
  int last_shot; // s, 0 = none yet
  uint32_t shot_count;
  uint16_t shots_today;
  int hour; // local time, -1 while unknown
  int minute;
  int year; // the local date, while hour >= 0
  uint8_t month;   // 1-12
  uint8_t day;     // 1-31
  uint8_t weekday; // 0 = Sunday
  bool wifi;

  ui_bean_source_t source;
  // there are beans to pick: always with Open Beans, with the local source once a bag
  // is stored; without, Ready shows the default zone and how to add beans, no picker
  bool beans;
  char web_address[32]; // where the web page is, "marax-display.local"
  bool has_bean;        // false until a bean is picked
  ui_bean_t bean;
  uint8_t recipe; // index into bean.recipes

  // warm-up after switching on
  uint32_t warmup_elapsed; // s since the warm-up started
  uint32_t warmup_total;   // s it's expected to take, the last measured cold start
  uint8_t warmup_samples[UI_WARMUP_SAMPLES]; // °C, oldest first, evenly spaced since the start
  uint16_t warmup_sample_count;
  uint16_t warmup_sample_interval; // s between two samples

  // brewing and the shot just pulled
  uint32_t brew_ms;     // pump running time, or the time of the shot held on screen
  uint32_t shot_number; // the shot just pulled
  uint8_t hold_left;    // % of the shot screen's hold time still to go
  uint8_t recent_shots[UI_RECENT_SHOTS]; // s, oldest first, the shot just pulled last
  uint8_t recent_count;
  uint32_t shots_since_start; // shots since the display started
  int32_t last_shot_ago;      // s since the last of those ended, -1 without one or when its time isn't known

  ui_widget_id_t widget; // what Ready shows on the right
} ui_model_t;

/** Called when a recipe is tapped on the Ready screen. */
typedef void (*ui_recipe_cb_t)(uint8_t index);

/** Called when the grind suggestion after a shot is tapped, with the suggested setting. */
typedef void (*ui_grind_cb_t)(float grind);

/** Where a tap asks to go; the firmware decides and shows the screen. */
typedef enum {
  UI_NAV_PICKER, // the bean card on Ready
  UI_NAV_EDITOR, // "Adjust recipe"
  UI_NAV_BACK,   // back or cancel on the picker and the editor
  UI_NAV_WAKE,   // a tap on the screensaver
  UI_NAV_SCAN,   // "Scan a new bag" on the picker
} ui_nav_t;
typedef void (*ui_nav_cb_t)(ui_nav_t target);

/** Called when a bean is picked, with its index in the list the picker shows. */
typedef void (*ui_bean_cb_t)(uint8_t index);

/** Called with the edited recipe when the editor's Save is tapped. */
typedef void (*ui_save_cb_t)(const ui_recipe_t *edited);

/**
 * The editor's save. Save sets BUSY itself before calling ui_save_cb_t; the firmware
 * answers with IDLE once the bean source saved it, or FAILED.
 */
typedef enum {
  UI_SAVE_IDLE,   // nothing pending; after BUSY, saved
  UI_SAVE_BUSY,   // waiting for Open Beans or the flash
  UI_SAVE_FAILED, // not saved, the edits stay for another try
} ui_save_state_t;

/** Builds the screens on the default display. Call once after lv_init and the display driver. */
void ui_init(void);

/** Shows the Ready screen with these values, or updates it when shown. */
void ui_show_ready(const ui_model_t *model);

/** Warm-up after switching on: countdown, temperature curve, progress. */
void ui_show_warmup(const ui_model_t *model);

/**
 * Coffee temperature out of the brew range: nothing but the temperature and what it's doing.
 * Also PREPARING, in the range or not: the coffee the same way, steam on the line below; and
 * NO WATER, with the refill on that line.
 */
void ui_show_out_of_range(const ui_model_t *model);

/** Pump running: shot time against the recipe's target zone. */
void ui_show_brewing(const ui_model_t *model);

/** The shot just pulled, judged against the recipe, with a grind suggestion. */
void ui_show_shot_done(const ui_model_t *model);

/**
 * "Which bean are you grinding?": the bags from the model's source, with Open Beans a
 * card to scan a new one at the end. current: the bean picked now, -1 for none. synced:
 * when the list was last fetched, "" while unknown or for the local source.
 */
void ui_show_picker(const ui_model_t *model, const ui_bean_t *beans, uint8_t count, int current, const char *synced);

/** Steppers for the current recipe's four values, starting from the model's values. */
void ui_show_editor(const ui_model_t *model);
void ui_editor_set_state(ui_save_state_t state);

/** Idle screen: the bean, the clock and the last shot, moved a little each minute. */
void ui_show_screensaver(const ui_model_t *model);

/** The camera picture on the scan screen: portrait, upright, RGB565, this size. */
#define UI_SCAN_IMAGE_WIDTH 243
#define UI_SCAN_IMAGE_HEIGHT 432

/** Scanning a new bag, from the live picture to the bag added in Open Beans. */
typedef enum {
  UI_SCAN_STARTING, // the camera is powering up, no picture yet
  UI_SCAN_PREVIEW,  // live picture, "Take photo"
  UI_SCAN_TAKING,   // the photo is being taken
  UI_SCAN_READING,  // Open Beans reads the label, the photo shown
  UI_SCAN_RESULT,   // brand and name found, "Add bag"
  UI_SCAN_ADDING,   // waiting for Open Beans to add it
  UI_SCAN_ERROR,    // title and message, "Retake"
} ui_scan_state_t;

typedef struct {
  ui_scan_state_t state;
  const lv_image_dsc_t *image; // the live picture or the photo taken, NULL for none
  uint32_t elapsed;            // s since reading started
  char brand[48];              // what the scan read, as ui_bean_t holds it
  char name[64];
  bool shop_photo; // the roaster's photo was found and goes with the bag
  char title[48];  // UI_SCAN_ERROR
  char message[160]; // UI_SCAN_ERROR; on UI_SCAN_RESULT why adding failed, "" if it didn't
} ui_scan_t;

/** What a tap on the scan screen asks for. */
typedef enum {
  UI_SCAN_TAKE,   // the UI shows UI_SCAN_TAKING itself
  UI_SCAN_ADD,    // the UI shows UI_SCAN_ADDING itself
  UI_SCAN_RETAKE,
  UI_SCAN_CANCEL,
} ui_scan_action_t;
typedef void (*ui_scan_cb_t)(ui_scan_action_t action);

void ui_show_scan(const ui_scan_t *scan);
/** Only the picture, for each frame of the live picture; image may be the one shown, redrawn. */
void ui_scan_set_image(const lv_image_dsc_t *image);
void ui_set_scan_cb(ui_scan_cb_t cb);

/** Called when the widget on Ready is swiped away, with the one asked for next. */
typedef void (*ui_widget_cb_t)(ui_widget_id_t next);

void ui_set_recipe_cb(ui_recipe_cb_t cb);
void ui_set_widget_cb(ui_widget_cb_t cb);
void ui_set_grind_cb(ui_grind_cb_t cb);
void ui_set_nav_cb(ui_nav_cb_t cb);
void ui_set_bean_cb(ui_bean_cb_t cb);
void ui_set_save_cb(ui_save_cb_t cb);

#ifdef __cplusplus
}
#endif
