// The shot just pulled: its time judged against the recipe, the last shots, and a grind
// setting to try next when it ran too fast or too slow. Mockup artboard 5.

#include <stdio.h>
#include <stdlib.h>

#include "../shot_rules.h"
#include "ui.h"
#include "ui_format.h"
#include "ui_parts.h"
#include "ui_screens.h"
#include "ui_theme.h"

#define CHART_HEIGHT 150

static struct {
  lv_obj_t *screen;
  ui_topbar_t bar;
  lv_obj_t *seconds, *tenths, *verdict, *delta;
  lv_obj_t *chart, *band, *bars[UI_RECENT_SHOTS], *bar_labels[UI_RECENT_SHOTS];
  lv_obj_t *actions, *suggest, *suggest_text, *adjust;
  lv_obj_t *hold;
  float suggested;
} d;

static ui_grind_cb_t grind_cb;

void ui_set_grind_cb(ui_grind_cb_t cb) {
  grind_cb = cb;
}

static void suggest_clicked(lv_event_t *e) {
  if (grind_cb) grind_cb(d.suggested);
}

void ui_shot_done_create(void) {
  d.screen = ui_screen_create();
  ui_topbar_create(&d.bar, d.screen);

  lv_obj_t *body = ui_box(d.screen);
  lv_obj_set_width(body, LV_PCT(100));
  lv_obj_set_flex_grow(body, 1);
  ui_flex(body, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, 16);

  lv_obj_t *left = ui_box(body);
  lv_obj_set_flex_grow(left, 1);
  lv_obj_set_style_pad_left(left, 8, 0);
  ui_flex(left, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, 18);
  lv_obj_t *time = ui_box(left);
  ui_flex(time, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 6);
  d.seconds = ui_label(time, &font_sg_digits_220, UI_COLOR_TEXT, "");
  lv_obj_set_style_text_letter_space(d.seconds, -8, 0);
  d.tenths = ui_label(time, &font_sg_digits_80, UI_COLOR_MUTED, "");
  lv_obj_set_style_margin_bottom(d.tenths, 6, 0);
  lv_obj_t *unit = ui_label(time, &font_sg_medium_40, UI_COLOR_MUTED, "s");
  lv_obj_set_style_margin_bottom(unit, 10, 0);
  lv_obj_t *judged = ui_box(left);
  ui_flex(judged, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 12);
  lv_obj_t *chip = ui_card(judged, UI_COLOR_READY, 16, 0);
  lv_obj_set_style_bg_opa(chip, UI_OPA_TINT, 0);
  lv_obj_set_style_pad_hor(chip, 14, 0);
  lv_obj_set_style_pad_ver(chip, 6, 0);
  d.verdict = ui_label(chip, &font_inter_semibold_14, UI_COLOR_READY, "");
  d.delta = ui_label(judged, &font_inter_medium_15, UI_COLOR_MUTED, "");

  // the last shots as bars against the target zone
  lv_obj_t *card = ui_card(body, UI_COLOR_CARD, 20, 0);
  lv_obj_set_width(card, 260);
  lv_obj_set_style_pad_hor(card, 20, 0);
  lv_obj_set_style_pad_ver(card, 18, 0);
  ui_flex(card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 10);
  ui_caption(card, "LAST SHOTS");
  d.chart = ui_box(card);
  lv_obj_set_size(d.chart, LV_PCT(100), CHART_HEIGHT + 22);
  d.band = ui_card(d.chart, UI_COLOR_READY, 0, 0);
  lv_obj_set_style_bg_opa(d.band, LV_OPA_10, 0);
  lv_obj_set_style_border_color(d.band, lv_color_hex(UI_COLOR_READY), 0);
  lv_obj_set_style_border_opa(d.band, LV_OPA_50, 0);
  lv_obj_set_style_border_width(d.band, 1, 0);
  lv_obj_set_style_border_side(d.band, LV_BORDER_SIDE_TOP | LV_BORDER_SIDE_BOTTOM, 0);
  for (int i = 0; i < UI_RECENT_SHOTS; i++) {
    d.bars[i] = ui_card(d.chart, UI_COLOR_RAISED, 5, 0);
    d.bar_labels[i] = ui_label(d.chart, &font_inter_semibold_12, UI_COLOR_MUTED, "");
  }

  d.actions = ui_box(d.screen);
  lv_obj_set_width(d.actions, LV_PCT(100));
  ui_flex(d.actions, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 12);
  d.suggest = ui_card(d.actions, UI_COLOR_CREMA, 14, 0);
  lv_obj_set_style_bg_opa(d.suggest, LV_OPA_20, 0);
  lv_obj_set_height(d.suggest, 56);
  lv_obj_set_flex_grow(d.suggest, 1);
  lv_obj_set_style_pad_hor(d.suggest, 20, 0);
  lv_obj_set_clickable(d.suggest, true);
  lv_obj_add_event_cb(d.suggest, suggest_clicked, LV_EVENT_CLICKED, NULL);
  ui_flex(d.suggest, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, 12);
  d.suggest_text = ui_label(d.suggest, &font_inter_semibold_14, UI_COLOR_CREMA, "");
  ui_label(d.suggest, &font_inter_medium_15, UI_COLOR_CREMA, "Tap to save to the recipe");
  d.adjust = ui_card(d.actions, UI_COLOR_CARD, 14, 0);
  lv_obj_set_height(d.adjust, 56);
  lv_obj_set_style_pad_hor(d.adjust, 20, 0);
  lv_obj_set_clickable(d.adjust, true);
  lv_obj_add_event_cb(d.adjust, ui_nav_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)UI_NAV_EDITOR);
  lv_obj_t *adjust_text = ui_label(d.adjust, &font_inter_medium_15, UI_COLOR_TEXT, "Adjust recipe");
  lv_obj_center(adjust_text);

  lv_obj_t *hold_track = ui_card(d.screen, UI_COLOR_LINE, 3, 0);
  lv_obj_set_size(hold_track, LV_PCT(100), 6);
  d.hold = ui_card(hold_track, UI_COLOR_MUTED, 3, 0);
  lv_obj_set_height(d.hold, 6);
}

static void update_chart(const ui_model_t *m, shot_target_t target, uint32_t color) {
  int bar_s = shot_bar_seconds(target);
  lv_obj_update_layout(d.chart);
  int32_t width = lv_obj_get_width(d.chart);
#define CHART_Y(s) ((int32_t)(CHART_HEIGHT - (int32_t)(s) * CHART_HEIGHT / bar_s))
  lv_obj_set_pos(d.band, 0, CHART_Y(target.max + 1));
  lv_obj_set_size(d.band, width, CHART_Y(target.min) - CHART_Y(target.max + 1));

  int n = m->recent_count < UI_RECENT_SHOTS ? m->recent_count : UI_RECENT_SHOTS;
  int slots = n > 6 ? n : 6; // a few shots don't stretch into wide blocks
  int32_t gap = 10, bar_w = (width - gap * (slots - 1)) / slots;
  for (int i = 0; i < UI_RECENT_SHOTS; i++) {
    bool shown = i < n;
    ui_hide(d.bars[i], !shown);
    ui_hide(d.bar_labels[i], !shown);
    if (!shown) continue;
    int s = m->recent_shots[i] < bar_s ? m->recent_shots[i] : bar_s;
    bool latest = i == n - 1;
    int32_t x = (int32_t)i * (bar_w + gap);
    lv_obj_set_pos(d.bars[i], x, CHART_Y(s));
    lv_obj_set_size(d.bars[i], bar_w, CHART_HEIGHT - CHART_Y(s));
    lv_obj_set_style_bg_color(d.bars[i], lv_color_hex(latest ? color : UI_COLOR_RAISED), 0);
    lv_label_set_text_fmt(d.bar_labels[i], "%u", (unsigned)m->recent_shots[i]);
    lv_obj_set_style_text_color(d.bar_labels[i], lv_color_hex(latest ? UI_COLOR_TEXT : UI_COLOR_MUTED), 0);
    lv_obj_update_layout(d.bar_labels[i]);
    lv_obj_set_pos(d.bar_labels[i], x + (bar_w - lv_obj_get_width(d.bar_labels[i])) / 2, CHART_HEIGHT + 6);
  }
#undef CHART_Y
}

void ui_show_shot_done(const ui_model_t *m) {
  const ui_recipe_t *rec = ui_current_recipe(m);
  shot_target_t target = shot_target_for(rec ? rec->time : 0);
  shot_verdict_t verdict = shot_judge(m->brew_ms, target);
  uint32_t color = verdict == SHOT_ON_TARGET ? UI_COLOR_READY : verdict == SHOT_TOO_SLOW ? UI_COLOR_HEAT : UI_COLOR_COOL;

  char number[24], title[40], info[128];
  ui_format_count(number, sizeof(number), m->shot_number);
  snprintf(title, sizeof(title), "SHOT %s", number);
  ui_topbar_set(&d.bar, color, UI_ICON_CHECK, title);
  int len = m->hour >= 0 ? snprintf(info, sizeof(info), "%02d:%02d", m->hour, m->minute) : 0;
  if (rec && len >= 0 && (size_t)len < sizeof(info)) {
    snprintf(info + len, sizeof(info) - (size_t)len, "%s%s  \xC2\xB7  %s", len ? "  \xC2\xB7  " : "", m->bean.name, rec->name);
  } else if (len == 0) {
    info[0] = '\0';
  }
  ui_topbar_set_info(&d.bar, info, false, m->wifi);

  lv_label_set_text_fmt(d.seconds, "%lu", (unsigned long)(m->brew_ms / 1000));
  lv_label_set_text_fmt(d.tenths, ".%lu", (unsigned long)(m->brew_ms / 100 % 10));
  static const char *names[] = {"On target", "Too fast", "Too slow"};
  lv_label_set_text(d.verdict, names[verdict]);
  lv_obj_set_style_text_color(d.verdict, lv_color_hex(color), 0);
  lv_obj_set_style_bg_color(lv_obj_get_parent(d.verdict), lv_color_hex(color), 0);

  // difference to the recipe's time in tenths, or to the zone without a recipe
  long tenths = (long)(m->brew_ms / 100);
  if (target.recipe) {
    long diff = tenths - target.recipe * 10;
    lv_label_set_text_fmt(d.delta, "%s%ld.%ld s against the %d s recipe", diff < 0 ? "\xE2\x88\x92" : "+",
                          labs(diff) / 10, labs(diff) % 10, target.recipe);
  } else {
    lv_label_set_text_fmt(d.delta, "Target zone %d\xE2\x80\x93%d s", target.min, target.max);
  }

  update_chart(m, target, color);

  const ui_limits_t *lim = rec ? &rec->grind_limits : NULL;
  bool suggest = rec && shot_suggest_grind(verdict, rec->grind, lim->step, lim->min, lim->max, &d.suggested);
  ui_hide(d.actions, !rec);
  ui_hide(d.suggest, !suggest);
  if (suggest) {
    char from[16], to[16];
    ui_format_step(from, sizeof(from), rec->grind, lim->step);
    ui_format_step(to, sizeof(to), d.suggested, lim->step);
    lv_label_set_text_fmt(d.suggest_text, "Grind one step %s: %s \xE2\x86\x92 %s",
                          verdict == SHOT_TOO_SLOW ? "coarser" : "finer", from, to);
  }

  lv_obj_update_layout(d.screen);
  int32_t track = lv_obj_get_width(lv_obj_get_parent(d.hold));
  lv_obj_set_width(d.hold, track * m->hold_left / 100);
  ui_load(d.screen);
}
