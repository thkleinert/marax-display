// Preparing: after the flush FLUSH FIRST asked for, until coffee and steam are both ready.
// One card each with its scale, amber on its way, green with a check once there; then Ready.

#include <stdio.h>

#include "ui.h"
#include "ui_parts.h"
#include "ui_screens.h"
#include "ui_theme.h"

// the steam scale: from STEAM_BELOW under the minimum to STEAM_ABOVE over it
#define STEAM_BELOW 20
#define STEAM_ABOVE 10

typedef struct {
  lv_obj_t *temp, *icon, *state;
} part_t;

static struct {
  lv_obj_t *screen;
  ui_topbar_t bar;
  part_t coffee, steam;
  ui_scale_t coffee_scale;
  lv_obj_t *steam_track, *steam_window, *steam_marker, *steam_from, *steam_min, *steam_to;
} p;

/** The card; its scale goes between the number and the target line. */
static lv_obj_t *create_part(part_t *part, lv_obj_t *parent, const char *caption) {
  lv_obj_t *card = ui_card(parent, UI_COLOR_CARD, 20, 0);
  lv_obj_set_style_pad_hor(card, 26, 0);
  lv_obj_set_style_pad_ver(card, 22, 0);
  lv_obj_set_height(card, LV_PCT(100));
  lv_obj_set_flex_grow(card, 1);
  ui_flex(card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, 0);

  lv_obj_t *top = ui_box(card);
  ui_flex(top, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 10);
  ui_caption(top, caption);
  lv_obj_t *row = ui_box(top);
  ui_flex(row, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 8);
  part->temp = ui_label(row, &font_sg_digits_156, UI_COLOR_HEAT, "");
  lv_obj_set_style_text_letter_space(part->temp, -4, 0);
  lv_obj_t *unit = ui_label(row, &font_sg_medium_40, UI_COLOR_MUTED, "\xC2\xB0" "C");
  lv_obj_set_style_margin_top(unit, 6, 0);
  return card;
}

static void create_state(part_t *part, lv_obj_t *card) {
  lv_obj_t *line = ui_box(card);
  ui_flex(line, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 8);
  part->icon = ui_label(line, &font_icons_20, UI_COLOR_READY, UI_ICON_CHECK);
  part->state = ui_label(line, &font_inter_semibold_19, UI_COLOR_HEAT, "");
}

/** Like the coffee scale (ui_scale_t), for steam against its minimum. */
static void create_steam_scale(lv_obj_t *card) {
  lv_obj_t *box = ui_box(card);
  lv_obj_set_width(box, LV_PCT(100));
  ui_flex(box, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 10);
  p.steam_track = ui_card(box, UI_COLOR_LINE, 5, 0);
  lv_obj_set_size(p.steam_track, LV_PCT(100), 10);
  lv_obj_set_overflow_visible(p.steam_track, true);
  p.steam_window = ui_card(p.steam_track, UI_COLOR_READY, 5, 0);
  lv_obj_set_style_bg_opa(p.steam_window, UI_OPA_DIM, 0);
  lv_obj_set_height(p.steam_window, 10);
  p.steam_marker = ui_card(p.steam_track, UI_COLOR_TEXT, 2, 0);
  lv_obj_set_size(p.steam_marker, 4, 24);
  lv_obj_set_y(p.steam_marker, -7);
  lv_obj_t *labels = ui_box(box);
  lv_obj_set_size(labels, LV_PCT(100), 16);
  p.steam_from = ui_label(labels, &font_inter_semibold_12, UI_COLOR_MUTED, "");
  p.steam_min = ui_label(labels, &font_inter_semibold_12, UI_COLOR_READY, "");
  p.steam_to = ui_label(labels, &font_inter_semibold_12, UI_COLOR_MUTED, "");
  lv_obj_align(p.steam_to, LV_ALIGN_TOP_RIGHT, 0, 0);
}

static void update_steam_scale(const ui_model_t *m, uint32_t color) {
  int from = m->steam_min - STEAM_BELOW, to = m->steam_min + STEAM_ABOVE;
  lv_obj_update_layout(p.steam_track);
  int32_t width = lv_obj_get_width(p.steam_track);
  int32_t x_min = (int32_t)(STEAM_BELOW * width / (STEAM_BELOW + STEAM_ABOVE));
  lv_obj_set_x(p.steam_window, x_min);
  lv_obj_set_width(p.steam_window, width - x_min);
  int t = m->steam_temp < from ? from : m->steam_temp > to ? to : m->steam_temp;
  // in the middle of its degree, as on the coffee scale
  int32_t x = (int32_t)((t - from) * width / (to - from)) + width / (2 * (to - from)) - 2;
  if (x < 0) x = 0;
  if (x > width - 4) x = width - 4;
  lv_obj_set_x(p.steam_marker, x);
  lv_obj_set_style_bg_color(p.steam_marker, lv_color_hex(color), 0);
  lv_label_set_text_fmt(p.steam_from, "%d", from);
  lv_label_set_text_fmt(p.steam_min, "%d \xC2\xB0" "C", m->steam_min);
  lv_obj_set_x(p.steam_min, x_min);
  lv_label_set_text_fmt(p.steam_to, "%d", to);
}

void ui_preparing_create(void) {
  p.screen = ui_screen_create();
  ui_topbar_create(&p.bar, p.screen);
  lv_obj_t *body = ui_box(p.screen);
  lv_obj_set_width(body, LV_PCT(100));
  lv_obj_set_flex_grow(body, 1);
  ui_flex(body, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 16);
  lv_obj_t *card = create_part(&p.coffee, body, "COFFEE");
  ui_scale_create(&p.coffee_scale, card);
  create_state(&p.coffee, card);
  card = create_part(&p.steam, body, "STEAM");
  create_steam_scale(card);
  create_state(&p.steam, card);
}

static uint32_t update_part(part_t *part, int temp, bool there) {
  uint32_t color = there ? UI_COLOR_READY : UI_COLOR_HEAT;
  lv_label_set_text_fmt(part->temp, "%d", temp);
  lv_obj_set_style_text_color(part->temp, lv_color_hex(color), 0);
  ui_hide(part->icon, !there);
  lv_label_set_text(part->state, there ? "Ready" : "On its way");
  lv_obj_set_style_text_color(part->state, lv_color_hex(color), 0);
  return color;
}

void ui_show_preparing(const ui_model_t *m) {
  ui_topbar_set_status(&p.bar, m);
  char info[16] = "";
  if (m->hour >= 0) snprintf(info, sizeof(info), "%02d:%02d", m->hour, m->minute);
  ui_topbar_set_info(&p.bar, info, true, m->wifi);

  uint32_t color = update_part(&p.coffee, m->hx_temp, m->hx_temp >= m->brew_min && m->hx_temp <= m->brew_max);
  ui_scale_update(&p.coffee_scale, m, color);
  color = update_part(&p.steam, m->steam_temp, m->steam_temp >= m->steam_min);
  update_steam_scale(m, color);
  ui_load(p.screen);
}
