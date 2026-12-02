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
} ui_model_t;

/** Called when a recipe is tapped on the Ready screen. */
typedef void (*ui_recipe_cb_t)(uint8_t index);

/** Builds the screens on the default display. Call once after lv_init and the display driver. */
void ui_init(void);

/** Shows the Ready screen with these values, or updates it when shown. */
void ui_show_ready(const ui_model_t *model);

void ui_set_recipe_cb(ui_recipe_cb_t cb);

#ifdef __cplusplus
}
#endif
