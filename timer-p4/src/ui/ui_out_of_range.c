// Out of the brew range, typically after a shot or steaming: nothing but the temperature,
// large, and what it's doing.

#include <stdio.h>

#include "ui.h"
#include "ui_parts.h"
#include "ui_screens.h"
#include "ui_theme.h"

static struct {
  lv_obj_t *screen;
  ui_topbar_t bar;
  lv_obj_t *temp, *hint;
  ui_scale_t scale;
} o;

void ui_out_of_range_create(void) {
  o.screen = ui_screen_create();
  ui_topbar_create(&o.bar, o.screen);

  lv_obj_t *middle = ui_box(o.screen);
  lv_obj_set_width(middle, LV_PCT(100));
  lv_obj_set_flex_grow(middle, 1);
  ui_flex(middle, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, 22);
  lv_obj_t *row = ui_box(middle);
  ui_flex(row, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, 10);
  o.temp = ui_label(row, &font_sg_digits_220, UI_COLOR_COOL, "");
  lv_obj_set_style_text_letter_space(o.temp, -6, 0);
  lv_obj_t *unit = ui_label(row, &font_sg_medium_40, UI_COLOR_MUTED, "\xC2\xB0" "C");
  lv_obj_set_style_margin_top(unit, 10, 0);
  o.hint = ui_label(middle, &font_inter_semibold_19, UI_COLOR_MUTED, "");

  lv_obj_t *bottom = ui_box(o.screen);
  lv_obj_set_width(bottom, LV_PCT(100));
  lv_obj_set_style_pad_hor(bottom, 40, 0);
  lv_obj_set_style_pad_bottom(bottom, 4, 0);
  ui_scale_create(&o.scale, bottom);
}

void ui_show_out_of_range(const ui_model_t *m) {
  // settling, above the range or below it: once warm, the screen shows nothing else (HEATING is
  // the first readings'). After a shot the coffee temperature first rises, then falls and may
  // dip below the range before it finds back, so neither arrow would be right for long.
  // PREPARING: the flush before a shot, amber like FLUSH FIRST and the warm-up, until coffee
  // and steam are both ready.
  bool settling = m->status == UI_STATUS_COOLING, preparing = m->status == UI_STATUS_PREPARING;
  uint32_t color = settling ? ui_settling_color(m) : UI_COLOR_HEAT;
  if (preparing) {
    ui_topbar_set_status(&o.bar, m);
  } else {
    ui_topbar_set(&o.bar, color, settling ? UI_ICON_WAVES : UI_ICON_ARROW_UP, settling ? "SETTLING" : "HEATING");
  }
  char info[16] = "";
  if (m->hour >= 0) snprintf(info, sizeof(info), "%02d:%02d", m->hour, m->minute);
  ui_topbar_set_info(&o.bar, info, true, m->wifi);

  lv_label_set_text_fmt(o.temp, "%d", m->hx_temp);
  lv_obj_set_style_text_color(o.temp, lv_color_hex(color), 0);
  lv_label_set_text(o.hint, settling    ? "Steadying for the next shot"
                            : preparing ? "Getting coffee and steam ready"
                                        : "Heating up to the brew range");
  ui_scale_update(&o.scale, m, color);
  ui_load(o.screen);
}
