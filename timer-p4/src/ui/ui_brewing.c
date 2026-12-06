// Brewing: the shot time in large digits, the recipe it's pulled for and a bar with the
// target zone around the recipe's time. Mockup artboard 4.

#include <stdio.h>

#include "../shot_rules.h"
#include "ui.h"
#include "ui_format.h"
#include "ui_parts.h"
#include "ui_screens.h"
#include "ui_theme.h"

#define BAR_HEIGHT 28

static struct {
  lv_obj_t *screen;
  ui_topbar_t bar;
  lv_obj_t *seconds, *tenths;
  int32_t seconds_width;
  lv_obj_t *recipe_card, *brand, *name, *amounts, *details, *no_bean;
  lv_obj_t *track, *zone, *fill;
  lv_obj_t *label_start, *label_min, *label_recipe, *label_max, *label_end;
} b;

void ui_brewing_create(void) {
  b.screen = ui_screen_create();
  lv_obj_set_style_pad_row(b.screen, 12, 0);
  ui_topbar_create(&b.bar, b.screen);

  lv_obj_t *body = ui_box(b.screen);
  lv_obj_set_width(body, LV_PCT(100));
  lv_obj_set_flex_grow(body, 1);
  ui_flex(body, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, 24);

  lv_obj_t *time = ui_box(body);
  lv_obj_set_style_pad_left(time, 8, 0);
  ui_flex(time, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 6);
  b.seconds = ui_label(time, &font_sg_digits_220, UI_COLOR_TEXT, "");
  lv_obj_set_style_text_letter_space(b.seconds, -8, 0);
  // room for two digits, right-aligned, so the time doesn't jump from 9 to 10 s (the
  // digits are proportional, so a leading space wouldn't be as wide as a digit)
  lv_point_t two;
  lv_text_get_size(&two, "00", &font_sg_digits_220, -8, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  b.seconds_width = two.x;
  lv_obj_set_width(b.seconds, b.seconds_width);
  lv_obj_set_style_text_align(b.seconds, LV_TEXT_ALIGN_RIGHT, 0);
  b.tenths = ui_label(time, &font_sg_digits_80, UI_COLOR_MUTED, "");
  lv_obj_set_style_margin_bottom(b.tenths, 6, 0);
  lv_obj_t *unit = ui_label(time, &font_sg_medium_40, UI_COLOR_MUTED, "s");
  lv_obj_set_style_margin_bottom(unit, 10, 0);

  b.recipe_card = ui_card(body, UI_COLOR_CARD, 20, 0);
  lv_obj_set_width(b.recipe_card, 236);
  lv_obj_set_style_pad_hor(b.recipe_card, 20, 0);
  lv_obj_set_style_pad_ver(b.recipe_card, 18, 0);
  ui_flex(b.recipe_card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 6);
  b.brand = ui_caption(b.recipe_card, "");
  b.name = ui_label(b.recipe_card, &font_inter_semibold_19, UI_COLOR_TEXT, "");
  lv_obj_set_width(b.name, LV_PCT(100));
  lv_label_set_long_mode(b.name, LV_LABEL_LONG_MODE_DOTS);
  b.amounts = ui_label(b.recipe_card, &font_sg_semibold_26, UI_COLOR_TEXT, "");
  lv_obj_set_style_margin_top(b.amounts, 8, 0);
  b.details = ui_label(b.recipe_card, &font_inter_medium_15, UI_COLOR_MUTED, "");
  lv_obj_set_width(b.details, LV_PCT(100));
  lv_label_set_long_mode(b.details, LV_LABEL_LONG_MODE_WRAP);
  b.no_bean = ui_label(b.recipe_card, &font_inter_medium_15, UI_COLOR_MUTED, "No bean picked, the zone is 25\xE2\x80\x93" "35 s.");
  lv_obj_set_width(b.no_bean, LV_PCT(100));
  lv_label_set_long_mode(b.no_bean, LV_LABEL_LONG_MODE_WRAP);

  // progress with the target zone, labels underneath
  lv_obj_t *progress = ui_box(b.screen);
  lv_obj_set_width(progress, LV_PCT(100));
  ui_flex(progress, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 8);
  b.track = ui_card(progress, UI_COLOR_CARD, 10, 0);
  lv_obj_set_size(b.track, LV_PCT(100), BAR_HEIGHT);
  lv_obj_set_style_clip_corner(b.track, true, 0);
  b.fill = ui_card(b.track, UI_COLOR_CREMA, 10, 0);
  lv_obj_set_height(b.fill, BAR_HEIGHT);
  // the zone is drawn over the fill, so it stays visible once the shot reaches it
  b.zone = ui_card(b.track, UI_COLOR_READY, 0, 0);
  lv_obj_set_height(b.zone, BAR_HEIGHT);
  lv_obj_set_style_bg_opa(b.zone, LV_OPA_20, 0);
  lv_obj_set_style_border_color(b.zone, lv_color_hex(UI_COLOR_READY), 0);
  lv_obj_set_style_border_width(b.zone, 2, 0);
  lv_obj_set_style_border_side(b.zone, LV_BORDER_SIDE_LEFT | LV_BORDER_SIDE_RIGHT, 0);

  lv_obj_t *labels = ui_box(progress);
  lv_obj_set_size(labels, LV_PCT(100), 18);
  b.label_start = ui_label(labels, &font_inter_semibold_12, UI_COLOR_MUTED, "0");
  b.label_min = ui_label(labels, &font_inter_semibold_12, UI_COLOR_MUTED, "");
  b.label_recipe = ui_label(labels, &font_inter_semibold_12, UI_COLOR_READY, "");
  b.label_max = ui_label(labels, &font_inter_semibold_12, UI_COLOR_MUTED, "");
  b.label_end = ui_label(labels, &font_inter_semibold_12, UI_COLOR_MUTED, "");
  lv_obj_align(b.label_end, LV_ALIGN_TOP_RIGHT, 0, 0);
}

/** Centres a label on x, kept inside the row. */
static void place_label(lv_obj_t *label, int32_t x, int32_t width, int align) {
  lv_obj_update_layout(label);
  int32_t w = lv_obj_get_width(label);
  int32_t left = align < 0 ? x : align > 0 ? x - w : x - w / 2;
  if (left < 0) left = 0;
  if (left > width - w) left = width - w;
  lv_obj_set_x(label, left);
}

void ui_show_brewing(const ui_model_t *m) {
  ui_topbar_set(&b.bar, UI_COLOR_CREMA, UI_ICON_COFFEE, "BREWING");
  char info[48];
  if (m->status == UI_STATUS_NO_DATA) {
    info[0] = '\0';
  } else {
    snprintf(info, sizeof(info), "Coffee %d\xC2\xB0     Steam %d\xC2\xB0", m->hx_temp, m->steam_temp);
  }
  ui_topbar_set_info(&b.bar, info, false, m->wifi);

  unsigned long seconds = (unsigned long)(m->brew_ms / 1000);
  lv_obj_set_width(b.seconds, seconds < 100 ? b.seconds_width : LV_SIZE_CONTENT); // a long flush gets a third digit
  lv_label_set_text_fmt(b.seconds, "%lu", seconds);
  lv_label_set_text_fmt(b.tenths, ".%lu", (unsigned long)(m->brew_ms / 100 % 10));

  const ui_recipe_t *rec = ui_current_recipe(m);
  ui_hide(b.no_bean, rec != NULL);
  // a picked bean without recipes still times against the default zone
  lv_label_set_text(b.no_bean, !m->open_beans ? "The target zone is 25\xE2\x80\x93" "35 s."
                               : m->has_bean  ? "No recipe for this bean, the zone is 25\xE2\x80\x93" "35 s."
                                              : "No bean picked, the zone is 25\xE2\x80\x93" "35 s.");
  ui_hide(b.amounts, rec == NULL);
  ui_hide(b.details, rec == NULL);
  if (m->has_bean) {
    char brand[sizeof(m->bean.brand)];
    ui_format_upper(brand, sizeof(brand), m->bean.brand);
    lv_label_set_text(b.brand, brand);
    lv_label_set_text(b.name, m->bean.name);
  } else {
    lv_label_set_text(b.brand, "SHOT");
    lv_label_set_text(b.name, "");
  }
  ui_hide(b.name, !m->has_bean);
  shot_target_t target = shot_target_for(rec ? rec->time : 0);
  if (rec) {
    char dose[16], yield[16], time[16], grind[16];
    ui_format_step(grind, sizeof(grind), rec->grind, rec->grind_limits.step);
    // "18.0 → 36 g" reads better without the first unit
    ui_format_decimal(dose, sizeof(dose), rec->dose);
    ui_format_yield(yield, sizeof(yield), rec->yield);
    lv_label_set_text_fmt(b.amounts, "%s \xE2\x86\x92 %s", dose, yield);
    ui_format_duration(time, sizeof(time), rec->time);
    if (target.recipe) {
      lv_label_set_text_fmt(b.details, "%s\nGrind %s  \xC2\xB7  %s", rec->name, grind, time);
    } else {
      lv_label_set_text_fmt(b.details, "%s\nGrind %s", rec->name, grind);
    }
  }

  int bar_s = shot_bar_seconds(target);
  lv_obj_update_layout(b.screen);
  int32_t width = lv_obj_get_width(b.track);
#define BAR_X(s) ((int32_t)((s) * width / bar_s))
  int32_t zone_from = BAR_X(target.min), zone_to = BAR_X(target.max + 1);
  lv_obj_set_x(b.zone, zone_from);
  lv_obj_set_width(b.zone, zone_to - zone_from);
  uint32_t ms = m->brew_ms < (uint32_t)bar_s * 1000 ? m->brew_ms : (uint32_t)bar_s * 1000;
  lv_obj_set_width(b.fill, (int32_t)((uint64_t)ms * (uint32_t)width / ((uint32_t)bar_s * 1000)));
  // past the zone the fill turns amber: time to stop
  bool late = shot_judge(m->brew_ms, target) == SHOT_TOO_SLOW;
  lv_obj_set_style_bg_color(b.fill, lv_color_hex(late ? UI_COLOR_HEAT : UI_COLOR_CREMA), 0);

  lv_label_set_text_fmt(b.label_min, "%d", target.min);
  lv_label_set_text_fmt(b.label_max, "%d", target.max);
  lv_label_set_text_fmt(b.label_end, "%d s", bar_s);
  place_label(b.label_min, zone_from, width, -1);
  place_label(b.label_max, zone_to, width, 1);
  ui_hide(b.label_recipe, !target.recipe);
  if (target.recipe) {
    lv_label_set_text_fmt(b.label_recipe, "%d", target.recipe);
    place_label(b.label_recipe, BAR_X(target.recipe) + BAR_X(1) / 2, width, 0);
  }
#undef BAR_X
  ui_load(b.screen);
}
