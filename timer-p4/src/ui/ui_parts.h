// Pieces several screens share: the screen itself, the top bar and the temperature scale.
#pragma once

#include "lvgl.h"
#include "ui.h"

#ifdef __cplusplus
extern "C" {
#endif

/** A full screen with the background and outer padding, its children in a column. */
lv_obj_t *ui_screen_create(void);

/** Status pill on the left, a line of info and the WiFi state on the right. */
typedef struct {
  lv_obj_t *pill, *icon, *text, *info, *wifi;
} ui_topbar_t;

void ui_topbar_create(ui_topbar_t *bar, lv_obj_t *parent);
void ui_topbar_set(ui_topbar_t *bar, uint32_t color, const char *icon, const char *text);
/** The machine's state in the pill; the flame is full while the heating element is on. */
void ui_topbar_set_status(ui_topbar_t *bar, const ui_model_t *m);

/** SETTLING's colour: orange above the brew range, blue below it, plain within it. */
uint32_t ui_settling_color(const ui_model_t *m);
/** Info text on the right, wifi: show the WiFi icon. */
void ui_topbar_set_info(ui_topbar_t *bar, const char *info, bool wifi, bool wifi_on);

/** A tile with a caption over a value, as on Ready; returns the value's label. */
lv_obj_t *ui_value_tile(lv_obj_t *parent, const char *caption, const lv_font_t *font, int32_t pad_v);

/** The coffee temperature on a scale from 90 to 100 °C with the brew range. */
typedef struct {
  lv_obj_t *track, *window, *marker, *window_label;
} ui_scale_t;

void ui_scale_create(ui_scale_t *scale, lv_obj_t *parent);
/** Call after the layout settled: positions depend on the track's width. */
void ui_scale_update(ui_scale_t *scale, const ui_model_t *m, uint32_t marker_color);

/** Sets or clears LV_OBJ_FLAG_HIDDEN. */
static inline void ui_hide(lv_obj_t *obj, bool hidden) {
  lv_obj_set_hidden(obj, hidden);
}

#ifdef __cplusplus
}
#endif
