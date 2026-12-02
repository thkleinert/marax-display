// Ready screen: coffee temperature against the brew range on the left, the bean being
// ground and its Open Beans recipe on the right. Mockup artboard 1.

#include <stdio.h>
#include <string.h>

#include "ui.h"
#include "ui_format.h"
#include "ui_screens.h"
#include "ui_theme.h"

#define SCALE_MIN 85 // °C at the left end of the scale
#define SCALE_MAX 100

static struct {
  lv_obj_t *screen;
  lv_obj_t *pill, *pill_icon, *pill_text;
  lv_obj_t *shots, *clock, *wifi;
  lv_obj_t *temp;
  lv_obj_t *track, *window, *marker, *window_label;
  lv_obj_t *steam, *last_shot, *today;
  lv_obj_t *bag, *brand, *name, *single_recipe;
  lv_obj_t *tabs, *tab[UI_MAX_RECIPES], *tab_label[UI_MAX_RECIPES];
  lv_obj_t *recipe_grid, *dose, *yield, *grind, *time;
  lv_obj_t *adjust, *no_bean;
} r;

static ui_recipe_cb_t recipe_cb;

void ui_set_recipe_cb(ui_recipe_cb_t cb) {
  recipe_cb = cb;
}

static void tab_clicked(lv_event_t *e) {
  uint8_t index = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
  if (recipe_cb) recipe_cb(index);
}

/** A tile with a caption over a value, the value label is returned. */
static lv_obj_t *value_tile(lv_obj_t *parent, const char *caption, const lv_font_t *font, int32_t pad_v) {
  lv_obj_t *tile = ui_card(parent, UI_COLOR_TILE, 14, 0);
  lv_obj_set_style_pad_hor(tile, 14, 0);
  lv_obj_set_style_pad_ver(tile, pad_v, 0);
  ui_flex(tile, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, 2);
  ui_caption(tile, caption);
  return ui_label(tile, font, UI_COLOR_TEXT, "");
}

static void create_top_bar(lv_obj_t *parent) {
  lv_obj_t *bar = ui_box(parent);
  lv_obj_set_size(bar, LV_PCT(100), 36);
  ui_flex(bar, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, 0);

  r.pill = ui_card(bar, UI_COLOR_READY, 18, 0);
  lv_obj_set_style_bg_opa(r.pill, UI_OPA_TINT, 0);
  lv_obj_set_style_pad_ver(r.pill, 7, 0);
  lv_obj_set_style_pad_left(r.pill, 12, 0);
  lv_obj_set_style_pad_right(r.pill, 16, 0);
  ui_flex(r.pill, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 8);
  r.pill_icon = ui_label(r.pill, &font_icons_20, UI_COLOR_READY, UI_ICON_FLAME);
  r.pill_text = ui_label(r.pill, &font_sg_semibold_16, UI_COLOR_READY, "READY");
  lv_obj_set_style_text_letter_space(r.pill_text, 2, 0);

  lv_obj_t *right = ui_box(bar);
  ui_flex(right, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, 18);
  r.shots = ui_label(right, &font_inter_medium_15, UI_COLOR_MUTED, "");
  r.clock = ui_label(right, &font_inter_medium_15, UI_COLOR_MUTED, "");
  r.wifi = ui_label(right, &font_icons_20, UI_COLOR_MUTED, UI_ICON_WIFI);
}

static void create_coffee_card(lv_obj_t *parent) {
  lv_obj_t *card = ui_card(parent, UI_COLOR_CARD, 20, 0);
  lv_obj_set_style_pad_hor(card, 26, 0);
  lv_obj_set_style_pad_ver(card, 22, 0);
  lv_obj_set_height(card, LV_PCT(100));
  lv_obj_set_flex_grow(card, 1);
  ui_flex(card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, 0);

  lv_obj_t *top = ui_box(card);
  ui_flex(top, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 10);
  ui_caption(top, "COFFEE");
  lv_obj_t *row = ui_box(top);
  ui_flex(row, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 8);
  r.temp = ui_label(row, &font_sg_digits_156, UI_COLOR_TEXT, "");
  lv_obj_set_style_text_letter_space(r.temp, -4, 0);
  lv_obj_t *unit = ui_label(row, &font_sg_medium_40, UI_COLOR_MUTED, "\xC2\xB0" "C");
  lv_obj_set_style_margin_top(unit, 6, 0);

  // scale from SCALE_MIN to SCALE_MAX with the brew range and a marker
  lv_obj_t *scale = ui_box(card);
  lv_obj_set_width(scale, LV_PCT(100));
  ui_flex(scale, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 10);
  r.track = ui_card(scale, UI_COLOR_LINE, 5, 0);
  lv_obj_set_size(r.track, LV_PCT(100), 10);
  lv_obj_set_overflow_visible(r.track, true);
  r.window = ui_card(r.track, UI_COLOR_READY, 5, 0);
  lv_obj_set_style_bg_opa(r.window, UI_OPA_DIM, 0);
  lv_obj_set_height(r.window, 10);
  r.marker = ui_card(r.track, UI_COLOR_TEXT, 2, 0);
  lv_obj_set_size(r.marker, 4, 24);
  lv_obj_set_y(r.marker, -7);

  lv_obj_t *labels = ui_box(scale);
  lv_obj_set_size(labels, LV_PCT(100), 16);
  char text[8];
  snprintf(text, sizeof(text), "%d", SCALE_MIN);
  ui_label(labels, &font_inter_semibold_12, UI_COLOR_MUTED, text);
  r.window_label = ui_label(labels, &font_inter_semibold_12, UI_COLOR_READY, "");
  snprintf(text, sizeof(text), "%d", SCALE_MAX);
  lv_obj_align(ui_label(labels, &font_inter_semibold_12, UI_COLOR_MUTED, text), LV_ALIGN_TOP_RIGHT, 0, 0);

  lv_obj_t *tiles = ui_box(card);
  lv_obj_set_width(tiles, LV_PCT(100));
  ui_flex(tiles, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 12);
  r.steam = value_tile(tiles, "STEAM", &font_sg_semibold_30, 12);
  r.last_shot = value_tile(tiles, "LAST SHOT", &font_sg_semibold_30, 12);
  r.today = value_tile(tiles, "TODAY", &font_sg_semibold_30, 12);
  lv_obj_set_flex_grow(lv_obj_get_parent(r.steam), 1);
  lv_obj_set_flex_grow(lv_obj_get_parent(r.last_shot), 1);
  lv_obj_set_flex_grow(lv_obj_get_parent(r.today), 1);
}

static void create_bean_card(lv_obj_t *parent) {
  lv_obj_t *card = ui_card(parent, UI_COLOR_CARD, 20, 18);
  lv_obj_set_size(card, 300, LV_PCT(100));
  ui_flex(card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 12);

  // bag, brand and name; tapping opens the bean picker
  lv_obj_t *head = ui_box(card);
  lv_obj_set_width(head, LV_PCT(100));
  ui_flex(head, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 12);
  r.bag = ui_card(head, 0x8E4A2A, 6, 0);
  lv_obj_set_size(r.bag, 44, 57);
  lv_obj_t *names = ui_box(head);
  lv_obj_set_flex_grow(names, 1);
  ui_flex(names, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 2);
  r.brand = ui_caption(names, "");
  r.name = ui_label(names, &font_inter_semibold_19, UI_COLOR_TEXT, "");
  lv_obj_set_width(r.name, LV_PCT(100));
  lv_label_set_long_mode(r.name, LV_LABEL_LONG_MODE_WRAP);
  r.single_recipe = ui_label(names, &font_inter_medium_15, UI_COLOR_MUTED, "");
  ui_label(head, &font_icons_20, UI_COLOR_MUTED, UI_ICON_CHEVRON_RIGHT);

  // one tab per recipe of the bean, scrolls sideways when they don't fit
  r.tabs = ui_card(card, UI_COLOR_TILE, 12, 4);
  lv_obj_set_width(r.tabs, LV_PCT(100));
  lv_obj_set_scrollable(r.tabs, true);
  lv_obj_set_scroll_dir(r.tabs, LV_DIR_HOR);
  lv_obj_set_scrollbar_mode(r.tabs, LV_SCROLLBAR_MODE_OFF);
  ui_flex(r.tabs, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 4);
  for (uint8_t i = 0; i < UI_MAX_RECIPES; i++) {
    lv_obj_t *tab = ui_card(r.tabs, UI_COLOR_RAISED, 9, 0);
    lv_obj_set_height(tab, 36);
    lv_obj_set_style_pad_hor(tab, 12, 0);
    lv_obj_set_clickable(tab, true);
    lv_obj_add_event_cb(tab, tab_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    lv_obj_t *label = ui_label(tab, &font_inter_semibold_14, UI_COLOR_MUTED, "");
    lv_obj_set_style_max_width(label, 136, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_center(label);
    r.tab[i] = tab;
    r.tab_label[i] = label;
  }

  // the recipe's four values, 2 × 2
  static const int32_t cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static const int32_t rows[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  r.recipe_grid = ui_box(card);
  lv_obj_set_width(r.recipe_grid, LV_PCT(100));
  lv_obj_set_flex_grow(r.recipe_grid, 1);
  lv_obj_set_grid_dsc_array(r.recipe_grid, cols, rows);
  lv_obj_set_style_pad_row(r.recipe_grid, 8, 0);
  lv_obj_set_style_pad_column(r.recipe_grid, 8, 0);
  lv_obj_t **values[] = {&r.dose, &r.yield, &r.grind, &r.time};
  const char *captions[] = {"IN", "OUT", "GRIND", "TIME"};
  for (int i = 0; i < 4; i++) {
    *values[i] = value_tile(r.recipe_grid, captions[i], &font_sg_semibold_26, 8);
    lv_obj_set_grid_cell(lv_obj_get_parent(*values[i]), LV_GRID_ALIGN_STRETCH, i % 2, 1, LV_GRID_ALIGN_STRETCH,
                         i / 2, 1);
  }
  lv_obj_set_style_text_color(r.grind, lv_color_hex(UI_COLOR_CREMA), 0);

  r.adjust = ui_card(card, UI_COLOR_LINE, 12, 0);
  lv_obj_set_size(r.adjust, LV_PCT(100), 44);
  lv_obj_set_style_pad_hor(r.adjust, 14, 0);
  lv_obj_set_clickable(r.adjust, true);
  ui_flex(r.adjust, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, 0);
  ui_label(r.adjust, &font_inter_medium_15, UI_COLOR_TEXT, "Adjust recipe");
  ui_label(r.adjust, &font_icons_20, UI_COLOR_TEXT, UI_ICON_CHEVRON_RIGHT);

  r.no_bean = ui_label(card, &font_inter_medium_15, UI_COLOR_MUTED, "Tap here to pick one of your open bags from Open Beans.");
  lv_obj_set_width(r.no_bean, LV_PCT(100));
  lv_label_set_long_mode(r.no_bean, LV_LABEL_LONG_MODE_WRAP);
}

void ui_ready_create(void) {
  r.screen = lv_obj_create(NULL);
  lv_obj_remove_style_all(r.screen);
  lv_obj_set_scrollable(r.screen, false);
  lv_obj_set_style_bg_color(r.screen, lv_color_hex(UI_COLOR_BG), 0);
  lv_obj_set_style_bg_opa(r.screen, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_top(r.screen, 20, 0);
  lv_obj_set_style_pad_hor(r.screen, 24, 0);
  lv_obj_set_style_pad_bottom(r.screen, 24, 0);
  ui_flex(r.screen, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 16);

  create_top_bar(r.screen);
  lv_obj_t *body = ui_box(r.screen);
  lv_obj_set_width(body, LV_PCT(100));
  lv_obj_set_flex_grow(body, 1);
  ui_flex(body, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 16);
  create_coffee_card(body);
  create_bean_card(body);
}

static void update_status(const ui_model_t *m) {
  uint32_t color = UI_COLOR_MUTED;
  const char *icon = UI_ICON_FLAME, *text = "NO DATA";
  switch (m->status) {
  case UI_STATUS_READY: color = UI_COLOR_READY, text = "READY"; break;
  case UI_STATUS_HEATING: color = UI_COLOR_HEAT, text = "HEATING"; break;
  case UI_STATUS_COOLING: color = UI_COLOR_COOL, icon = UI_ICON_ARROW_DOWN, text = "SETTLING"; break;
  case UI_STATUS_NO_DATA: break;
  }
  lv_obj_set_style_bg_color(r.pill, lv_color_hex(color), 0);
  lv_obj_set_style_text_color(r.pill_icon, lv_color_hex(color), 0);
  lv_obj_set_style_text_color(r.pill_text, lv_color_hex(color), 0);
  lv_label_set_text(r.pill_icon, icon);
  lv_label_set_text(r.pill_text, text);
  // the flame shows the heating element: full colour while it heats, faint while it rests
  lv_obj_set_style_text_opa(r.pill_icon, m->heating || m->status == UI_STATUS_COOLING ? LV_OPA_COVER : LV_OPA_40, 0);

  char text_buf[32], count[24];
  ui_format_count(count, sizeof(count), m->shot_count);
  snprintf(text_buf, sizeof(text_buf), "%s shots", count);
  lv_label_set_text(r.shots, text_buf);
  lv_obj_set_hidden(r.clock, m->hour < 0);
  if (m->hour >= 0) lv_label_set_text_fmt(r.clock, "%02d:%02d", m->hour, m->minute);
  lv_label_set_text(r.wifi, m->wifi ? UI_ICON_WIFI : UI_ICON_WIFI_OFF);
}

static int32_t scale_x(int temp, int32_t width) {
  if (temp < SCALE_MIN) temp = SCALE_MIN;
  if (temp > SCALE_MAX) temp = SCALE_MAX;
  return (int32_t)((temp - SCALE_MIN) * width / (SCALE_MAX - SCALE_MIN));
}

static void update_coffee(const ui_model_t *m) {
  bool valid = m->status != UI_STATUS_NO_DATA;
  if (valid) {
    lv_label_set_text_fmt(r.temp, "%d", m->hx_temp);
  } else {
    lv_label_set_text(r.temp, "--");
  }

  lv_obj_update_layout(r.screen);
  int32_t width = lv_obj_get_width(r.track);
  // the window covers whole degrees: 93-94 °C runs from 93.0 to 95.0 on the scale
  int32_t from = scale_x(m->brew_min, width), to = scale_x(m->brew_max + 1, width);
  lv_obj_set_x(r.window, from);
  lv_obj_set_width(r.window, to - from);
  lv_obj_set_hidden(r.marker, !valid);
  // the marker sits in the middle of its degree
  lv_obj_set_x(r.marker, scale_x(m->hx_temp, width) + width / (2 * (SCALE_MAX - SCALE_MIN)) - 2);
  if (m->brew_min == m->brew_max) {
    lv_label_set_text_fmt(r.window_label, "%d \xC2\xB0" "C", m->brew_min);
  } else {
    lv_label_set_text_fmt(r.window_label, "%d\xE2\x80\x93%d \xC2\xB0" "C", m->brew_min, m->brew_max);
  }
  lv_obj_set_x(r.window_label, from);

  if (valid) {
    lv_label_set_text_fmt(r.steam, "%d\xC2\xB0", m->steam_temp);
  } else {
    lv_label_set_text(r.steam, "--");
  }
  char text[16];
  if (m->last_shot > 0) {
    ui_format_duration(text, sizeof(text), m->last_shot);
  } else {
    snprintf(text, sizeof(text), "--");
  }
  lv_label_set_text(r.last_shot, text);
  lv_label_set_text_fmt(r.today, "%u", (unsigned)m->shots_today);
}

static void update_bean(const ui_model_t *m) {
  const ui_bean_t *b = &m->bean;
  bool has = m->has_bean && b->recipe_count > 0;
  lv_obj_set_hidden(r.no_bean, has);
  lv_obj_set_hidden(r.tabs, !has || b->recipe_count < 2);
  lv_obj_set_hidden(r.recipe_grid, !has);
  lv_obj_set_hidden(r.adjust, !has);
  lv_obj_set_hidden(r.single_recipe, !has || b->recipe_count != 1);
  if (!m->has_bean) {
    lv_label_set_text(r.brand, "NO BEAN PICKED");
    lv_label_set_text(r.name, "Which bean are you grinding?");
    lv_obj_set_style_bg_color(r.bag, lv_color_hex(UI_COLOR_LINE), 0);
    return;
  }
  char brand[sizeof(b->brand)];
  ui_format_upper(brand, sizeof(brand), b->brand);
  lv_label_set_text(r.brand, brand);
  lv_label_set_text(r.name, b->name);
  lv_obj_set_style_bg_color(r.bag, lv_color_hex(b->bag_color), 0);
  if (!has) return;

  uint8_t selected = m->recipe < b->recipe_count ? m->recipe : 0;
  for (uint8_t t = 0; t < UI_MAX_RECIPES; t++) {
    lv_obj_set_hidden(r.tab[t], t >= b->recipe_count);
    if (t >= b->recipe_count) continue;
    bool on = t == selected;
    lv_label_set_text(r.tab_label[t], b->recipes[t].name);
    lv_obj_set_style_bg_opa(r.tab[t], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_color(r.tab_label[t], lv_color_hex(on ? UI_COLOR_TEXT : UI_COLOR_MUTED), 0);
  }
  if (b->recipe_count > 1) lv_obj_scroll_to_view(r.tab[selected], LV_ANIM_OFF);

  const ui_recipe_t *rec = &b->recipes[selected];
  lv_label_set_text(r.single_recipe, rec->name);
  char text[24];
  ui_format_dose(text, sizeof(text), rec->dose);
  lv_label_set_text(r.dose, text);
  ui_format_yield(text, sizeof(text), rec->yield);
  lv_label_set_text(r.yield, text);
  lv_label_set_text_fmt(r.grind, "%d", rec->grind);
  ui_format_duration(text, sizeof(text), rec->time);
  lv_label_set_text(r.time, text);
}

void ui_show_ready(const ui_model_t *model) {
  update_status(model);
  update_bean(model);
  update_coffee(model); // last: positions the scale after the layout settled
  if (lv_screen_active() != r.screen) lv_screen_load(r.screen);
}
