// Shots widget: how many shots today, the recent ones as bars against the target zone,
// the last one and their average, and the machine's count. Without the clock "today"
// can't be told apart from yesterday, so it counts the shots since the display started.

#include <stdio.h>

#include "../shot_rules.h"
#include "ui.h"
#include "ui_format.h"
#include "ui_parts.h"
#include "ui_screens.h"
#include "ui_theme.h"
#include "ui_widget.h"

#define CHART_HEIGHT 100

static struct {
  lv_obj_t *card, *caption, *row, *count, *unit;
  lv_obj_t *chart, *band, *bars[UI_RECENT_SHOTS], *bar_labels[UI_RECENT_SHOTS], *empty;
  lv_obj_t *last, *last_ago, *average, *average_of;
  lv_obj_t *total;
} s;

/** A tile like Ready's, with a line under the value. */
static lv_obj_t *tile(lv_obj_t *parent, const char *caption, lv_obj_t **sub) {
  lv_obj_t *value = ui_value_tile(parent, caption, &font_sg_semibold_26, 10);
  lv_obj_t *t = lv_obj_get_parent(value);
  lv_obj_set_flex_grow(t, 1);
  lv_obj_set_width(t, 1); // with the grow: both tiles as wide, whatever their text
  *sub = ui_label(t, &font_inter_medium_15, UI_COLOR_MUTED, "");
  return value;
}

static void create(lv_obj_t *slot, lv_obj_t *corner) {
  lv_obj_t *card = ui_card(slot, UI_COLOR_CARD, 20, 0);
  s.card = card;
  lv_obj_set_size(card, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_pad_hor(card, 20, 0);
  lv_obj_set_style_pad_ver(card, 18, 0);
  ui_flex(card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, 0);

  lv_obj_t *head = ui_box(card);
  ui_flex(head, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 10);
  s.caption = ui_caption(head, "");
  lv_obj_t *row = ui_box(head);
  s.row = row;
  ui_flex(row, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 10);
  s.count = ui_label(row, &font_sg_digits_80, UI_COLOR_TEXT, "");
  lv_obj_set_style_text_letter_space(s.count, -2, 0);
  s.unit = ui_label(row, &font_inter_semibold_19, UI_COLOR_MUTED, "");
  lv_obj_set_style_margin_bottom(s.unit, 16, 0);

  // the recent shots as bars, the target zone behind them
  s.chart = ui_box(card);
  lv_obj_set_size(s.chart, LV_PCT(100), CHART_HEIGHT + 20);
  s.band = ui_card(s.chart, UI_COLOR_READY, 0, 0);
  lv_obj_set_style_bg_opa(s.band, LV_OPA_10, 0);
  lv_obj_set_style_border_color(s.band, lv_color_hex(UI_COLOR_READY), 0);
  lv_obj_set_style_border_opa(s.band, LV_OPA_50, 0);
  lv_obj_set_style_border_width(s.band, 1, 0);
  lv_obj_set_style_border_side(s.band, LV_BORDER_SIDE_TOP | LV_BORDER_SIDE_BOTTOM, 0);
  for (int i = 0; i < UI_RECENT_SHOTS; i++) {
    s.bars[i] = ui_card(s.chart, UI_COLOR_RAISED, 4, 0);
    s.bar_labels[i] = ui_label(s.chart, &font_inter_semibold_12, UI_COLOR_MUTED, "");
  }
  s.empty = ui_label(s.chart, &font_inter_medium_15, UI_COLOR_MUTED, "No shots since the display started.");
  lv_obj_set_width(s.empty, LV_PCT(100));
  lv_label_set_long_mode(s.empty, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_align(s.empty, LV_ALIGN_LEFT_MID, 0, 0);

  lv_obj_t *tiles = ui_box(card);
  lv_obj_set_width(tiles, LV_PCT(100));
  ui_flex(tiles, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 10);
  s.last = tile(tiles, "LAST", &s.last_ago);
  s.average = tile(tiles, "AVERAGE", &s.average_of);

  s.total = ui_label(card, &font_inter_medium_15, UI_COLOR_MUTED, "");
}

static void update_chart(const ui_model_t *m) {
  const ui_recipe_t *rec = m->beans ? ui_current_recipe(m) : NULL;
  shot_target_t target = shot_target_for(rec ? rec->time : 0);
  int bar_s = shot_bar_seconds(target);
  lv_obj_update_layout(s.chart);
  int32_t width = lv_obj_get_width(s.chart);
#define CHART_Y(sec) ((int32_t)(CHART_HEIGHT - (int32_t)(sec) * CHART_HEIGHT / bar_s))
  int n = m->recent_count < UI_RECENT_SHOTS ? m->recent_count : UI_RECENT_SHOTS;
  ui_hide(s.empty, n > 0);
  ui_hide(s.band, n == 0);
  lv_obj_set_pos(s.band, 0, CHART_Y(target.max + 1));
  lv_obj_set_size(s.band, width, CHART_Y(target.min) - CHART_Y(target.max + 1));
  int32_t gap = 8, bar_w = (width - gap * (UI_RECENT_SHOTS - 1)) / UI_RECENT_SHOTS;
  for (int i = 0; i < UI_RECENT_SHOTS; i++) {
    bool shown = i < n;
    ui_hide(s.bars[i], !shown);
    ui_hide(s.bar_labels[i], !shown);
    if (!shown) continue;
    int sec = m->recent_shots[i] < bar_s ? m->recent_shots[i] : bar_s;
    bool latest = i == n - 1;
    int32_t x = (int32_t)i * (bar_w + gap);
    lv_obj_set_pos(s.bars[i], x, CHART_Y(sec));
    lv_obj_set_size(s.bars[i], bar_w, CHART_HEIGHT - CHART_Y(sec));
    lv_obj_set_style_bg_color(s.bars[i], lv_color_hex(latest ? UI_COLOR_CREMA : UI_COLOR_RAISED), 0);
    lv_label_set_text_fmt(s.bar_labels[i], "%u", (unsigned)m->recent_shots[i]);
    lv_obj_set_style_text_color(s.bar_labels[i], lv_color_hex(latest ? UI_COLOR_TEXT : UI_COLOR_MUTED), 0);
    lv_obj_update_layout(s.bar_labels[i]);
    lv_obj_set_pos(s.bar_labels[i], x + (bar_w - lv_obj_get_width(s.bar_labels[i])) / 2, CHART_HEIGHT + 4);
  }
#undef CHART_Y
}

static bool update(const ui_model_t *m) {
  bool clock = m->hour >= 0;
  uint32_t count = clock ? m->shots_today : m->shots_since_start;
  // when they're counted goes in the caption, so the line stays short: "6 shots"; four digits
  // still fit beside "shots", with five it doesn't fit (measured below) and joins the caption
  const char *unit = count == 1 ? "shot" : "shots";
  lv_label_set_text(s.caption, clock ? "TODAY" : "SINCE START");
  lv_label_set_text_fmt(s.count, "%lu", (unsigned long)count);
  lv_label_set_text(s.unit, unit);
  ui_hide(s.unit, false);
  lv_obj_update_layout(s.card);
  if (lv_obj_get_width(s.row) > lv_obj_get_content_width(s.card)) {
    ui_hide(s.unit, true);
    char caption[32];
    ui_format_upper(caption, sizeof(caption), unit);
    lv_label_set_text_fmt(s.caption, "%s %s", caption, clock ? "TODAY" : "SINCE START");
  }

  update_chart(m);

  char text[32];
  if (m->last_shot > 0) {
    ui_format_duration(text, sizeof(text), m->last_shot);
  } else {
    snprintf(text, sizeof(text), "--");
  }
  lv_label_set_text(s.last, text);
  if (m->last_shot_ago >= 0) {
    ui_format_ago(text, sizeof(text), m->last_shot_ago);
  } else {
    snprintf(text, sizeof(text), m->last_shot > 0 ? "earlier" : "none yet");
  }
  lv_label_set_text(s.last_ago, text);

  int n = m->recent_count < UI_RECENT_SHOTS ? m->recent_count : UI_RECENT_SHOTS;
  ui_format_average(text, sizeof(text), m->recent_shots, n);
  lv_label_set_text(s.average, text);
  if (n > 1) {
    lv_label_set_text_fmt(s.average_of, "of the last %d", n);
  } else {
    lv_label_set_text(s.average_of, n == 1 ? "of the last shot" : "none yet");
  }

  char total[24];
  ui_format_count(total, sizeof(total), m->shot_count);
  lv_label_set_text_fmt(s.total, "%s shots on the machine", total);
  return true;
}

const ui_widget_t ui_widget_shots = {
    .id = UI_WIDGET_SHOTS,
    .key = "shots",
    .name = "Shots",
    .create = create,
    .update = update,
};
