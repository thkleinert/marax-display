// The widgets Ready can show on its right half, see ui_widget.h.

#include "ui_widget.h"

#include <string.h>

extern const ui_widget_t ui_widget_bean;  // ui_widget_bean.c
extern const ui_widget_t ui_widget_shots; // ui_widget_shots.c
extern const ui_widget_t ui_widget_clock; // ui_widget_clock.c

// in the order of ui_widget_id_t, which is the order a swipe steps through
static const ui_widget_t *const widgets[UI_WIDGET_COUNT] = {
    [UI_WIDGET_BEAN] = &ui_widget_bean,
    [UI_WIDGET_SHOTS] = &ui_widget_shots,
    [UI_WIDGET_CLOCK] = &ui_widget_clock,
};

const ui_widget_t *ui_widget_get(ui_widget_id_t id) {
  return (unsigned)id < UI_WIDGET_COUNT ? widgets[id] : widgets[UI_WIDGET_BEAN];
}

int ui_widget_find(const char *key) {
  for (int i = 0; i < UI_WIDGET_COUNT; i++) {
    if (strcmp(widgets[i]->key, key) == 0) return i;
  }
  return -1;
}
