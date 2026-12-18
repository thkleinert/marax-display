#include "ui_parts.h"

#include <stdio.h>

#include "ui_theme.h"

#define SCALE_MIN 90 // °C at the left end of the scale
#define SCALE_MAX 100

lv_obj_t *ui_screen_create(void) {
  lv_obj_t *screen = lv_obj_create(NULL);
  lv_obj_remove_style_all(screen);
  lv_obj_set_scrollable(screen, false);
  lv_obj_set_style_bg_color(screen, lv_color_hex(UI_COLOR_BG), 0);
  lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_top(screen, 20, 0);
  lv_obj_set_style_pad_hor(screen, 24, 0);
  lv_obj_set_style_pad_bottom(screen, 24, 0);
  ui_flex(screen, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 16);
  return screen;
}

void ui_topbar_create(ui_topbar_t *bar, lv_obj_t *parent) {
  lv_obj_t *row = ui_box(parent);
  lv_obj_set_size(row, LV_PCT(100), 36);
  ui_flex(row, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, 16);

  bar->pill = ui_card(row, UI_COLOR_READY, 18, 0);
  lv_obj_set_style_bg_opa(bar->pill, UI_OPA_TINT, 0);
  lv_obj_set_style_pad_ver(bar->pill, 7, 0);
  lv_obj_set_style_pad_left(bar->pill, 12, 0);
  lv_obj_set_style_pad_right(bar->pill, 16, 0);
  ui_flex(bar->pill, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 8);
  bar->icon = ui_label(bar->pill, &font_icons_20, UI_COLOR_READY, "");
  bar->text = ui_label(bar->pill, &font_sg_semibold_16, UI_COLOR_READY, "");
  lv_obj_set_style_text_letter_space(bar->text, 2, 0);

  lv_obj_t *right = ui_box(row);
  lv_obj_set_flex_grow(right, 1);
  ui_flex(right, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, 18);
  bar->info = ui_label(right, &font_inter_medium_15, UI_COLOR_MUTED, "");
  lv_label_set_long_mode(bar->info, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_max_width(bar->info, 520, 0);
  bar->wifi = ui_label(right, &font_icons_20, UI_COLOR_MUTED, UI_ICON_WIFI);
}

void ui_topbar_set(ui_topbar_t *bar, uint32_t color, const char *icon, const char *text) {
  lv_obj_set_style_bg_color(bar->pill, lv_color_hex(color), 0);
  lv_obj_set_style_text_color(bar->icon, lv_color_hex(color), 0);
  lv_obj_set_style_text_color(bar->text, lv_color_hex(color), 0);
  lv_obj_set_style_text_opa(bar->icon, LV_OPA_COVER, 0);
  lv_label_set_text(bar->icon, icon);
  lv_label_set_text(bar->text, text);
}

uint32_t ui_settling_color(const ui_model_t *m) {
  return m->hx_temp > m->brew_max ? UI_COLOR_HOT : m->hx_temp < m->brew_min ? UI_COLOR_COOL : UI_COLOR_TEXT;
}

void ui_topbar_set_status(ui_topbar_t *bar, const ui_model_t *m) {
  switch (m->status) {
  case UI_STATUS_READY: ui_topbar_set(bar, UI_COLOR_READY, UI_ICON_FLAME, "READY"); break;
  case UI_STATUS_FLUSH_FIRST: ui_topbar_set(bar, UI_COLOR_HEAT, UI_ICON_FLAME, "FLUSH FIRST"); break;
  case UI_STATUS_PREPARING: ui_topbar_set(bar, UI_COLOR_HEAT, UI_ICON_FLAME, "PREPARING"); break;
  case UI_STATUS_NO_WATER: ui_topbar_set(bar, UI_COLOR_ALERT, UI_ICON_ALERT, "REFILL WATER"); return;
  case UI_STATUS_HEATING: ui_topbar_set(bar, UI_COLOR_HEAT, UI_ICON_FLAME, "HEATING"); break;
  case UI_STATUS_COOLING: // up and down after a shot or a flush, not one way: waves, not an arrow
    ui_topbar_set(bar, ui_settling_color(m), UI_ICON_WAVES, "SETTLING");
    return;
  case UI_STATUS_NO_DATA: ui_topbar_set(bar, UI_COLOR_MUTED, UI_ICON_FLAME, "NO DATA"); break;
  }
  // the flame shows the heating element: full while it heats, faint while it rests
  lv_obj_set_style_text_opa(bar->icon, m->heating ? LV_OPA_COVER : LV_OPA_40, 0);
}

void ui_topbar_set_info(ui_topbar_t *bar, const char *info, bool wifi, bool wifi_on) {
  lv_label_set_text(bar->info, info);
  ui_hide(bar->wifi, !wifi);
  lv_label_set_text(bar->wifi, wifi_on ? UI_ICON_WIFI : UI_ICON_WIFI_OFF);
}

lv_obj_t *ui_value_tile(lv_obj_t *parent, const char *caption, const lv_font_t *font, int32_t pad_v) {
  lv_obj_t *tile = ui_card(parent, UI_COLOR_TILE, 14, 0);
  lv_obj_set_style_pad_hor(tile, 14, 0);
  lv_obj_set_style_pad_ver(tile, pad_v, 0);
  ui_flex(tile, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, 2);
  ui_caption(tile, caption);
  return ui_label(tile, font, UI_COLOR_TEXT, "");
}

void ui_scale_create(ui_scale_t *scale, lv_obj_t *parent) {
  lv_obj_t *box = ui_box(parent);
  lv_obj_set_width(box, LV_PCT(100));
  ui_flex(box, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 10);
  scale->track = ui_card(box, UI_COLOR_LINE, 5, 0);
  lv_obj_set_size(scale->track, LV_PCT(100), 10);
  lv_obj_set_overflow_visible(scale->track, true);
  scale->window = ui_card(scale->track, UI_COLOR_READY, 5, 0);
  lv_obj_set_style_bg_opa(scale->window, UI_OPA_DIM, 0);
  lv_obj_set_height(scale->window, 10);
  scale->marker = ui_card(scale->track, UI_COLOR_TEXT, 2, 0);
  lv_obj_set_size(scale->marker, 4, 24);
  lv_obj_set_y(scale->marker, -7);

  lv_obj_t *labels = ui_box(box);
  lv_obj_set_size(labels, LV_PCT(100), 16);
  char text[8];
  snprintf(text, sizeof(text), "%d", SCALE_MIN);
  ui_label(labels, &font_inter_semibold_12, UI_COLOR_MUTED, text);
  scale->window_label = ui_label(labels, &font_inter_semibold_12, UI_COLOR_READY, "");
  snprintf(text, sizeof(text), "%d", SCALE_MAX);
  lv_obj_align(ui_label(labels, &font_inter_semibold_12, UI_COLOR_MUTED, text), LV_ALIGN_TOP_RIGHT, 0, 0);
}

static int32_t scale_x(int temp, int32_t width) {
  if (temp < SCALE_MIN) temp = SCALE_MIN;
  if (temp > SCALE_MAX) temp = SCALE_MAX;
  return (int32_t)((temp - SCALE_MIN) * width / (SCALE_MAX - SCALE_MIN));
}

void ui_scale_update(ui_scale_t *scale, const ui_model_t *m, uint32_t marker_color) {
  lv_obj_update_layout(scale->track);
  int32_t width = lv_obj_get_width(scale->track);
  // the window covers whole degrees: 93-94 °C runs from 93.0 to 95.0 on the scale
  int32_t from = scale_x(m->brew_min, width), to = scale_x(m->brew_max + 1, width);
  lv_obj_set_x(scale->window, from);
  lv_obj_set_width(scale->window, to - from);
  if (m->brew_min == m->brew_max) {
    lv_label_set_text_fmt(scale->window_label, "%d \xC2\xB0" "C", m->brew_min);
  } else {
    lv_label_set_text_fmt(scale->window_label, "%d\xE2\x80\x93%d \xC2\xB0" "C", m->brew_min, m->brew_max);
  }
  lv_obj_set_x(scale->window_label, from);

  ui_hide(scale->marker, m->status == UI_STATUS_NO_DATA);
  lv_obj_set_style_bg_color(scale->marker, lv_color_hex(marker_color), 0);
  // in the middle of its degree, kept on the track past either end
  int32_t x = scale_x(m->hx_temp, width) + width / (2 * (SCALE_MAX - SCALE_MIN)) - 2;
  if (x > width - 4) x = width - 4;
  lv_obj_set_x(scale->marker, x);
}
