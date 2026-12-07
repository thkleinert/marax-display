// Widgets: what the right half of the Ready screen shows, next to the machine's
// temperatures. Ready hosts one at a time in a slot of 300 × 384 px; model.widget says
// which. A widget is plain LVGL drawing the model, so it renders in the simulator too.
//
// To add one: a ui_widget_<name>.c defining a ui_widget_t, its id in ui_widget_id_t
// (ui.h, before UI_WIDGET_COUNT) and its entry in ui_widget.c's list. The web page and
// /api/settings offer it by its key. See timer-p4/README.md, "Widgets".
#pragma once

#include <stdbool.h>

#include "lvgl.h"
#include "ui.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  ui_widget_id_t id;
  const char *key;  // "bean": stored in NVS, sent and taken by /api/settings
  const char *name; // "Bean": on the web page

  /**
   * Builds the widget, when Ready shows it for the first time after another one. slot:
   * the right half, an empty box of 300 px × the body's height; the widget fills it. corner:
   * an empty box of 300 px over the top right of the coffee card, shown instead of the
   * slot while update() returns false; most widgets leave it empty. Everything the
   * previous widget built in both is gone. Taps: add LVGL events to the widget's own
   * objects (ui_nav_clicked asks the firmware for a screen); a horizontal swipe over the
   * slot is Ready's, it switches widgets, and so is one over the corner's side of the coffee
   * card while the slot is hidden (keep the corner's objects unclickable for it).
   */
  void (*create)(lv_obj_t *slot, lv_obj_t *corner);

  /**
   * Draws the model, on every update of Ready (about once a second). Returns false when
   * there's nothing for the slot: Ready then gives the coffee card the whole width, with
   * the target zone, and shows the corner.
   */
  bool (*update)(const ui_model_t *m);
} ui_widget_t;

/** The widget with this id, the bean card for an unknown one. */
const ui_widget_t *ui_widget_get(ui_widget_id_t id);

/** The id of the widget with this key, -1 for none. */
int ui_widget_find(const char *key);

#ifdef __cplusplus
}
#endif
