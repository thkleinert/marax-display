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
void ui_brewing_create(void);
void ui_shot_done_create(void);

/** Loads the screen unless it's shown already. */
void ui_load(lv_obj_t *screen);

/** The recipe the bean card shows, NULL without a bean or recipe. */
const ui_recipe_t *ui_current_recipe(const ui_model_t *m);

#ifdef __cplusplus
}
#endif
