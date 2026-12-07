// Clock widget: the time, large, with the weekday and the date. The time comes from the
// network (SNTP) in the time zone set on the web page; until it has come, a dash.

#include <stdio.h>

#include "ui.h"
#include "ui_format.h"
#include "ui_parts.h"
#include "ui_theme.h"
#include "ui_widget.h"

static struct {
  lv_obj_t *time, *weekday, *date;
} c;

static void create(lv_obj_t *slot, lv_obj_t *corner) {
  lv_obj_t *card = ui_card(slot, UI_COLOR_CARD, 20, 0);
  lv_obj_set_size(card, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_pad_hor(card, 20, 0);
  lv_obj_set_style_pad_ver(card, 18, 0);
  ui_flex(card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 0);
  ui_caption(card, "TIME");

  lv_obj_t *middle = ui_box(card);
  lv_obj_set_width(middle, LV_PCT(100));
  lv_obj_set_flex_grow(middle, 1);
  ui_flex(middle, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, 4);
  c.time = ui_label(middle, &font_sg_digits_80, UI_COLOR_TEXT, "");
  lv_obj_set_style_text_letter_space(c.time, -2, 0);
  lv_obj_set_style_margin_bottom(c.time, 10, 0);
  c.weekday = ui_label(middle, &font_inter_semibold_19, UI_COLOR_TEXT, "");
  c.date = ui_label(middle, &font_inter_medium_15, UI_COLOR_MUTED, "");
  lv_obj_set_width(c.date, LV_PCT(100));
  lv_label_set_long_mode(c.date, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_style_text_align(c.date, LV_TEXT_ALIGN_CENTER, 0);
}

static bool update(const ui_model_t *m) {
  if (m->hour < 0) {
    // the digit fonts have no em dash; their minus sign is as long
    lv_label_set_text(c.time, "\xE2\x88\x92");
    lv_obj_set_style_text_color(c.time, lv_color_hex(UI_COLOR_MUTED), 0);
    ui_hide(c.weekday, true);
    lv_label_set_text(c.date, "Waiting for the time from the network.");
    return true;
  }
  char text[32];
  ui_format_time(text, sizeof(text), m->hour, m->minute);
  lv_label_set_text(c.time, text);
  lv_obj_set_style_text_color(c.time, lv_color_hex(UI_COLOR_TEXT), 0);
  ui_hide(c.weekday, false);
  lv_label_set_text(c.weekday, ui_format_weekday(m->weekday));
  ui_format_date(text, sizeof(text), m->day, m->month, m->year);
  lv_label_set_text(c.date, text);
  return true;
}

const ui_widget_t ui_widget_clock = {
    .id = UI_WIDGET_CLOCK,
    .key = "clock",
    .name = "Clock",
    .create = create,
    .update = update,
};
