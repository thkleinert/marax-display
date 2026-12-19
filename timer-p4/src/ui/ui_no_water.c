// REFILL WATER: the machine stopped heating because its tank ran dry. Nothing else can
// happen until the tank is back, so the whole screen says what to do, and nothing else.

#include <stdio.h>

#include "ui.h"
#include "ui_parts.h"
#include "ui_screens.h"
#include "ui_theme.h"

static struct {
  lv_obj_t *screen;
  ui_topbar_t bar;
} n;

void ui_no_water_create(void) {
  n.screen = ui_screen_create();
  ui_topbar_create(&n.bar, n.screen);

  lv_obj_t *middle = ui_box(n.screen);
  lv_obj_set_width(middle, LV_PCT(100));
  lv_obj_set_flex_grow(middle, 1);
  ui_flex(middle, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, 14);
  lv_obj_t *ring = ui_card(middle, UI_COLOR_ALERT, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(ring, UI_OPA_TINT, 0);
  lv_obj_set_size(ring, 96, 96);
  lv_obj_set_style_margin_bottom(ring, 8, 0);
  lv_obj_center(ui_label(ring, &font_icons_32, UI_COLOR_ALERT, UI_ICON_ALERT));
  ui_label(middle, &font_sg_semibold_30, UI_COLOR_TEXT, "Refill the water tank");
  lv_obj_t *hint = ui_label(middle, &font_inter_semibold_19, UI_COLOR_MUTED,
                            "The machine stopped heating. It carries on once the tank is back.");
  lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
}

void ui_show_no_water(const ui_model_t *m) {
  ui_topbar_set_status(&n.bar, m);
  char info[16] = "";
  if (m->hour >= 0) snprintf(info, sizeof(info), "%02d:%02d", m->hour, m->minute);
  ui_topbar_set_info(&n.bar, info, true, m->wifi);
  ui_load(n.screen);
}
