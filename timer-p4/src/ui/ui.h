// The display's screens, built with LVGL 9. The firmware fills a ui_model_t from the
// machine, the pump and Open Beans and hands it over; the screens only draw it. The
// same code renders on the ESP32-P4 and, for screenshots, on a PC (see sim/).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UI_MAX_RECIPES 8
#define UI_RECENT_SHOTS 8
#define UI_WARMUP_SAMPLES 120

typedef enum {
  UI_STATUS_NO_DATA, // no valid machine data
  UI_STATUS_HEATING, // coffee temperature below the brew range
  UI_STATUS_COOLING, // above it, settling after a shot or steaming
  UI_STATUS_READY,   // in the brew range and no longer rising
} ui_status_t;

/** One Open Beans recipe, values as the display shows them (grinder offset applied). */
typedef struct {
  char name[40];
  float dose;  // g
  float yield; // g
  int grind;
  int grind_min; // limits of the grind setting, for suggestions
  int grind_max;
  int grind_step;
  int time; // s
} ui_recipe_t;

typedef struct {
  char brand[48];
  char name[64];
  uint32_t bag_color; // placeholder colour until the bag photo is loaded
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
  int last_shot; // s, 0 = none yet
  uint32_t shot_count;
  uint16_t shots_today;
  int hour; // local time, -1 while unknown
  int minute;
  bool wifi;

  bool has_bean; // false until a bean is picked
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
} ui_model_t;

/** Called when a recipe is tapped on the Ready screen. */
typedef void (*ui_recipe_cb_t)(uint8_t index);

/** Called when the grind suggestion after a shot is tapped, with the suggested setting. */
typedef void (*ui_grind_cb_t)(int grind);

/** Builds the screens on the default display. Call once after lv_init and the display driver. */
void ui_init(void);

/** Shows the Ready screen with these values, or updates it when shown. */
void ui_show_ready(const ui_model_t *model);

/** Warm-up after switching on: countdown, temperature curve, progress. */
void ui_show_warmup(const ui_model_t *model);

/** Coffee temperature out of the brew range: nothing but the temperature and where it heads. */
void ui_show_out_of_range(const ui_model_t *model);

/** Pump running: shot time against the recipe's target zone. */
void ui_show_brewing(const ui_model_t *model);

/** The shot just pulled, judged against the recipe, with a grind suggestion. */
void ui_show_shot_done(const ui_model_t *model);

void ui_set_recipe_cb(ui_recipe_cb_t cb);
void ui_set_grind_cb(ui_grind_cb_t cb);

#ifdef __cplusplus
}
#endif
