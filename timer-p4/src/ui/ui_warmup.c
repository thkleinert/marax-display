// Warm-up screen: how long until the machine is ready, the coffee temperature so far and
// where it's heading, and how far the warm-up has come. Mockup artboard 2.

#include <stdio.h>

#include "ui.h"
#include "ui_format.h"
#include "ui_parts.h"
#include "ui_screens.h"
#include "ui_theme.h"

#define CHART_HEIGHT 96
#define CHART_TEMP_MIN 20 // °C at the bottom of the chart, lower starts extend it
#define CHART_TEMP_FALLBACK 95 // °C, the top's brew range until the machine reports one

static struct {
  lv_obj_t *screen;
  ui_topbar_t bar;
  lv_obj_t *countdown, *temp, *steam;
  lv_obj_t *chart, *past, *ahead, *target, *dot;
  lv_obj_t *fill, *elapsed, *learned;
} w;

// lv_line keeps a pointer to its points, so they live here
static lv_point_precise_t past_points[UI_WARMUP_SAMPLES];
static lv_point_precise_t ahead_points[3];
static lv_point_precise_t target_points[2];

static lv_obj_t *chart_line(lv_obj_t *parent, uint32_t color, int32_t width, bool dashed) {
  lv_obj_t *line = lv_line_create(parent);
  lv_obj_set_style_line_color(line, lv_color_hex(color), 0);
  lv_obj_set_style_line_width(line, width, 0);
  lv_obj_set_style_line_rounded(line, true, 0);
  if (dashed) {
    lv_obj_set_style_line_dash_width(line, width > 2 ? 3 : 4, 0);
    lv_obj_set_style_line_dash_gap(line, 7, 0);
  }
  return line;
}

void ui_warmup_create(void) {
  w.screen = ui_screen_create();
  ui_topbar_create(&w.bar, w.screen);

  lv_obj_t *card = ui_card(w.screen, UI_COLOR_CARD, 20, 0);
  lv_obj_set_width(card, LV_PCT(100));
  lv_obj_set_flex_grow(card, 1);
  lv_obj_set_style_pad_hor(card, 28, 0);
  lv_obj_set_style_pad_ver(card, 24, 0);
  ui_flex(card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, 0);

  lv_obj_t *top = ui_box(card);
  lv_obj_set_width(top, LV_PCT(100));
  ui_flex(top, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, 0);
  lv_obj_t *left = ui_box(top);
  ui_flex(left, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 10);
  ui_caption(left, "READY IN ABOUT");
  w.countdown = ui_label(left, &font_sg_digits_128, UI_COLOR_TEXT, "");
  lv_obj_set_style_text_letter_space(w.countdown, -3, 0);
  lv_obj_t *right = ui_box(top);
  ui_flex(right, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 8);
  ui_caption(right, "COFFEE");
  w.temp = ui_label(right, &font_sg_digits_64, UI_COLOR_HEAT, "");
  w.steam = ui_label(right, &font_inter_medium_15, UI_COLOR_MUTED, "");

  // temperature since switching on (solid) and the way to the brew range (dashed)
  w.chart = ui_box(card);
  lv_obj_set_size(w.chart, LV_PCT(100), CHART_HEIGHT);
  lv_obj_set_overflow_visible(w.chart, true);
  w.target = chart_line(w.chart, UI_COLOR_READY, 2, true);
  lv_obj_set_style_line_opa(w.target, LV_OPA_60, 0);
  w.ahead = chart_line(w.chart, UI_COLOR_RAISED, 3, true);
  w.past = chart_line(w.chart, UI_COLOR_HEAT, 3, false);
  w.dot = ui_card(w.chart, UI_COLOR_HEAT, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_size(w.dot, 12, 12);

  lv_obj_t *progress = ui_box(card);
  lv_obj_set_width(progress, LV_PCT(100));
  ui_flex(progress, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 10);
  lv_obj_t *track = ui_card(progress, UI_COLOR_LINE, 6, 0);
  lv_obj_set_size(track, LV_PCT(100), 12);
  w.fill = ui_card(track, UI_COLOR_HEAT, 6, 0);
  lv_obj_set_height(w.fill, 12);
  lv_obj_t *footer = ui_box(progress);
  lv_obj_set_width(footer, LV_PCT(100));
  ui_flex(footer, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, 0);
  w.elapsed = ui_label(footer, &font_inter_medium_15, UI_COLOR_MUTED, "");
  w.learned = ui_label(footer, &font_inter_medium_15, UI_COLOR_MUTED, "");
}

static void update_chart(const ui_model_t *m) {
  lv_obj_update_layout(w.chart);
  int32_t width = lv_obj_get_width(w.chart);
  uint32_t span = m->warmup_total > m->warmup_elapsed ? m->warmup_total : m->warmup_elapsed;
  if (span == 0) span = 1;

  // before the machine reports its brew range, a typical one
  int low = CHART_TEMP_MIN, high = (m->brew_max > 0 ? m->brew_max : CHART_TEMP_FALLBACK) + 4;
  for (uint16_t i = 0; i < m->warmup_sample_count; i++) {
    if (m->warmup_samples[i] && m->warmup_samples[i] < low) low = m->warmup_samples[i];
    if (m->warmup_samples[i] > high) high = m->warmup_samples[i];
  }
  if (high <= low) high = low + 1;
#define CHART_X(t) ((lv_value_precise_t)((uint64_t)(t) * (uint32_t)width / span))
#define CHART_Y(temp) ((lv_value_precise_t)(CHART_HEIGHT - ((temp) - low) * CHART_HEIGHT / (high - low)))

  target_points[0].x = 0;
  target_points[1].x = width;
  target_points[0].y = target_points[1].y = CHART_Y(m->brew_min);
  lv_line_set_points(w.target, target_points, 2);
  ui_hide(w.target, m->brew_min <= 0);

  uint16_t n = 0;
  for (uint16_t i = 0; i < m->warmup_sample_count && i < UI_WARMUP_SAMPLES; i++) {
    if (!m->warmup_samples[i]) continue; // no machine data at that moment
    past_points[n].x = CHART_X((uint32_t)i * m->warmup_sample_interval);
    past_points[n].y = CHART_Y(m->warmup_samples[i]);
    n++;
  }
  lv_line_set_points(w.past, past_points, n);

  // from the latest reading to the brew range at the expected end, bending like the
  // real curve: fast first, then flattening
  lv_value_precise_t x0 = CHART_X(m->warmup_elapsed), y0 = CHART_Y(m->hx_temp);
  lv_value_precise_t x1 = CHART_X(span), y1 = CHART_Y(m->brew_min);
  ahead_points[0].x = x0;
  ahead_points[0].y = y0;
  ahead_points[1].x = x0 + (x1 - x0) * 2 / 5;
  ahead_points[1].y = y1 + (y0 - y1) / 4;
  ahead_points[2].x = x1;
  ahead_points[2].y = y1;
  bool ahead = m->warmup_total > 0 && m->warmup_elapsed < span && m->status != UI_STATUS_NO_DATA &&
               m->brew_min > 0;
  ui_hide(w.ahead, !ahead);
  if (ahead) lv_line_set_points(w.ahead, ahead_points, 3);

  ui_hide(w.dot, m->status == UI_STATUS_NO_DATA);
  lv_obj_set_pos(w.dot, (int32_t)x0 - 6, (int32_t)y0 - 6);
#undef CHART_X
#undef CHART_Y
}

void ui_show_warmup(const ui_model_t *m) {
  ui_topbar_set(&w.bar, UI_COLOR_HEAT, UI_ICON_FLAME, "WARMING UP");
  lv_obj_set_style_text_opa(w.bar.icon, m->heating ? LV_OPA_COVER : LV_OPA_40, 0);
  char count[24], info[48];
  ui_format_count(count, sizeof(count), m->shot_count);
  if (m->hour >= 0) {
    snprintf(info, sizeof(info), "%s shots     %02d:%02d", count, m->hour, m->minute);
  } else {
    snprintf(info, sizeof(info), "%s shots", count);
  }
  ui_topbar_set_info(&w.bar, info, true, m->wifi);

  uint32_t left = m->warmup_total > m->warmup_elapsed ? m->warmup_total - m->warmup_elapsed : 0;
  if (m->warmup_total == 0) {
    lv_label_set_text(w.countdown, "--"); // no cold start measured yet
  } else {
    lv_label_set_text_fmt(w.countdown, "%lu:%02lu", (unsigned long)(left / 60), (unsigned long)(left % 60));
  }
  if (m->status == UI_STATUS_NO_DATA) {
    lv_label_set_text(w.temp, "--");
    lv_label_set_text(w.steam, "");
  } else {
    lv_label_set_text_fmt(w.temp, "%d\xC2\xB0", m->hx_temp);
    lv_label_set_text_fmt(w.steam, "Steam %d\xC2\xB0", m->steam_temp);
  }

  lv_obj_update_layout(w.screen);
  int32_t track = lv_obj_get_width(lv_obj_get_parent(w.fill));
  uint32_t done = m->warmup_total ? m->warmup_elapsed * 100 / m->warmup_total : 0;
  if (done > 100) done = 100;
  lv_obj_set_width(w.fill, track * (int32_t)done / 100);
  lv_label_set_text_fmt(w.elapsed, "On for %lu:%02lu", (unsigned long)(m->warmup_elapsed / 60),
                        (unsigned long)(m->warmup_elapsed % 60));
  if (m->warmup_total == 0) {
    lv_label_set_text(w.learned, "The first cold start is being measured");
  } else {
    lv_label_set_text_fmt(w.learned, "Your last cold start took %lu min", (unsigned long)((m->warmup_total + 30) / 60));
  }

  update_chart(m);
  ui_load(w.screen);
}
