// Internal to the UI: each screen's builder.
#pragma once

#include "lvgl.h"
#include "ui.h"

#ifdef __cplusplus
extern "C" {
#endif

void ui_ready_create(void);
void ui_warmup_create(void);
void ui_out_of_range_create(void);
void ui_preparing_create(void);
void ui_brewing_create(void);
void ui_shot_done_create(void);
void ui_picker_create(void);
void ui_editor_create(void);
void ui_screensaver_create(void);
void ui_scan_create(void);

/** Tells the firmware where a tap asks to go. */
void ui_nav(ui_nav_t target);

/** LV_EVENT_CLICKED handler that calls ui_nav with the target in the user data. */
void ui_nav_clicked(lv_event_t *e);

/** Loads the screen unless it's shown already. */
void ui_load(lv_obj_t *screen);

/** The recipe the bean card shows, NULL without a bean or recipe. */
const ui_recipe_t *ui_current_recipe(const ui_model_t *m);

#ifdef __cplusplus
}
#endif
