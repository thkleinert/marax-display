// Ready screen: coffee temperature against the brew range on the left, the bean being
// ground and its recipe on the right. Without beans to pick, the coffee card takes the
// whole width, with the default zone and, for the local source, where to add beans.

#include <stdio.h>
#include <string.h>

#include "../shot_rules.h"
#include "ui.h"
#include "ui_format.h"
#include "ui_parts.h"
#include "ui_screens.h"
#include "ui_theme.h"

static struct {
  lv_obj_t *screen;
  ui_topbar_t bar;
  ui_scale_t scale;
  lv_obj_t *temp;
  lv_obj_t *steam, *last_shot, *today, *zone;
  lv_obj_t *bean_card, *bag, *photo, *brand, *name, *single_recipe;
  lv_obj_t *tabs, *tab[UI_MAX_RECIPES], *tab_label[UI_MAX_RECIPES];
  lv_obj_t *recipe_grid, *dose, *yield, *grind, *time;
  lv_obj_t *adjust, *no_bean;
  lv_obj_t *hint, *hint_address; // where to add beans, while the display has none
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

  ui_scale_create(&r.scale, card);

  lv_obj_t *tiles = ui_box(card);
  lv_obj_set_width(tiles, LV_PCT(100));
  ui_flex(tiles, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 12);
  r.steam = value_tile(tiles, "STEAM", &font_sg_semibold_30, 12);
  r.last_shot = value_tile(tiles, "LAST SHOT", &font_sg_semibold_30, 12);
  r.today = value_tile(tiles, "TODAY", &font_sg_semibold_30, 12);
  r.zone = value_tile(tiles, "TARGET", &font_sg_semibold_30, 12); // only without beans
  shot_target_t zone = shot_target_for(0);
  lv_label_set_text_fmt(r.zone, "%d\xE2\x80\x93%d s", zone.min, zone.max);
  lv_obj_set_flex_grow(lv_obj_get_parent(r.steam), 1);
  lv_obj_set_flex_grow(lv_obj_get_parent(r.last_shot), 1);
  lv_obj_set_flex_grow(lv_obj_get_parent(r.today), 1);
  lv_obj_set_flex_grow(lv_obj_get_parent(r.zone), 1);

  // no beans stored on the display yet: next to the temperature, where to add them
  r.hint = ui_box(card);
  lv_obj_set_floating(r.hint, true);
  lv_obj_set_width(r.hint, 300);
  lv_obj_align(r.hint, LV_ALIGN_TOP_RIGHT, 0, 4);
  ui_flex(r.hint, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 6);
  lv_obj_t *head = ui_box(r.hint);
  ui_flex(head, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 8);
  ui_label(head, &font_icons_20, UI_COLOR_CREMA, UI_ICON_BEAN);
  ui_caption(head, "BEANS AND RECIPES");
  lv_obj_t *text = ui_label(r.hint, &font_inter_medium_15, UI_COLOR_MUTED,
                            "Add your beans and their recipes on the web page, then pick one here:");
  lv_obj_set_width(text, LV_PCT(100));
  lv_label_set_long_mode(text, LV_LABEL_LONG_MODE_WRAP);
  r.hint_address = ui_label(r.hint, &font_inter_semibold_19, UI_COLOR_TEXT, "");
}

static void create_bean_card(lv_obj_t *parent) {
  lv_obj_t *card = ui_card(parent, UI_COLOR_CARD, 20, 18);
  r.bean_card = card;
  lv_obj_set_size(card, 300, LV_PCT(100));
  ui_flex(card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 12);

  // bag, brand and name; tapping opens the bean picker
  lv_obj_t *head = ui_box(card);
  lv_obj_set_width(head, LV_PCT(100));
  lv_obj_set_clickable(head, true);
  lv_obj_add_event_cb(head, ui_nav_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)UI_NAV_PICKER);
  ui_flex(head, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 12);
  r.bag = ui_card(head, 0x8E4A2A, 6, 0);
  lv_obj_set_size(r.bag, 44, 57);
  lv_obj_set_style_clip_corner(r.bag, true, 0);
  r.photo = lv_image_create(r.bag);
  lv_obj_set_size(r.photo, LV_PCT(100), LV_PCT(100));
  lv_image_set_inner_align(r.photo, LV_IMAGE_ALIGN_COVER);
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
  lv_obj_set_clickable(r.tabs, true); // a drag between the tabs scrolls too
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
  lv_obj_add_event_cb(r.adjust, ui_nav_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)UI_NAV_EDITOR);
  ui_flex(r.adjust, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, 0);
  ui_label(r.adjust, &font_inter_medium_15, UI_COLOR_TEXT, "Adjust recipe");
  ui_label(r.adjust, &font_icons_20, UI_COLOR_TEXT, UI_ICON_CHEVRON_RIGHT);

  r.no_bean = ui_label(card, &font_inter_medium_15, UI_COLOR_MUTED, "Tap here to pick one of your open bags from Open Beans.");
  lv_obj_set_width(r.no_bean, LV_PCT(100));
  lv_label_set_long_mode(r.no_bean, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_flex_grow(r.no_bean, 1);
  lv_obj_set_clickable(r.no_bean, true);
  lv_obj_add_event_cb(r.no_bean, ui_nav_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)UI_NAV_PICKER);
}

void ui_ready_create(void) {
  r.screen = ui_screen_create();
  ui_topbar_create(&r.bar, r.screen);
  lv_obj_t *body = ui_box(r.screen);
  lv_obj_set_width(body, LV_PCT(100));
  lv_obj_set_flex_grow(body, 1);
  ui_flex(body, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 16);
  create_coffee_card(body);
  create_bean_card(body);
}

static void update_status(const ui_model_t *m) {
  ui_topbar_set_status(&r.bar, m);
  char count[24], info[48];
  ui_format_count(count, sizeof(count), m->shot_count);
  if (m->hour >= 0) {
    snprintf(info, sizeof(info), "%s shots     %02d:%02d", count, m->hour, m->minute);
  } else {
    snprintf(info, sizeof(info), "%s shots", count);
  }
  ui_topbar_set_info(&r.bar, info, true, m->wifi);
}

static void update_coffee(const ui_model_t *m) {
  bool valid = m->status != UI_STATUS_NO_DATA;
  if (valid) {
    lv_label_set_text_fmt(r.temp, "%d", m->hx_temp);
  } else {
    lv_label_set_text(r.temp, "--");
  }

  ui_scale_update(&r.scale, m, UI_COLOR_TEXT);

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
  // without beans to pick the coffee card takes the whole width, with the default zone
  bool local = m->source == UI_BEANS_LOCAL;
  ui_hide(r.bean_card, !m->beans);
  ui_hide(lv_obj_get_parent(r.zone), m->beans);
  ui_hide(r.hint, m->beans || !local);
  if (!m->beans) {
    lv_label_set_text_fmt(r.hint_address, "http://%s", m->web_address);
    return;
  }
  const ui_bean_t *b = &m->bean;
  bool has = m->has_bean && b->recipe_count > 0;
  ui_hide(r.no_bean, has);
  if (!m->has_bean) {
    lv_label_set_text(r.no_bean, local ? "Tap here to pick one of your bags."
                                       : "Tap here to pick one of your open bags from Open Beans.");
  } else if (local) {
    lv_label_set_text_fmt(r.no_bean, "This bean has no recipe yet. Tap here to pick another bag, or add one on the "
                                     "web page:\nhttp://%s", m->web_address);
  } else {
    lv_label_set_text(r.no_bean, "This bean has no recipe yet. Add one in Open Beans, or tap here to pick another bag.");
  }
  ui_hide(r.tabs, !has || b->recipe_count < 2);
  ui_hide(r.recipe_grid, !has);
  ui_hide(r.adjust, !has);
  ui_hide(r.single_recipe, !has || b->recipe_count != 1);
  if (!m->has_bean) {
    lv_label_set_text(r.brand, "NO BEAN PICKED");
    lv_label_set_text(r.name, "Which bean are you grinding?");
    lv_obj_set_style_bg_color(r.bag, lv_color_hex(UI_COLOR_LINE), 0);
    ui_hide(r.photo, true);
    return;
  }
  char brand[sizeof(b->brand)];
  ui_format_upper(brand, sizeof(brand), b->brand);
  lv_label_set_text(r.brand, brand);
  lv_label_set_text(r.name, b->name);
  lv_obj_set_style_bg_color(r.bag, lv_color_hex(b->photo ? UI_COLOR_LINE : b->bag_color), 0);
  ui_hide(r.photo, b->photo == NULL);
  if (b->photo) lv_image_set_src(r.photo, b->photo);
  if (!has) return;

  uint8_t selected = m->recipe < b->recipe_count ? m->recipe : 0;
  for (uint8_t t = 0; t < UI_MAX_RECIPES; t++) {
    ui_hide(r.tab[t], t >= b->recipe_count);
    if (t >= b->recipe_count) continue;
    bool on = t == selected;
    lv_label_set_text(r.tab_label[t], b->recipes[t].name);
    lv_obj_set_style_bg_opa(r.tab[t], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_color(r.tab_label[t], lv_color_hex(on ? UI_COLOR_TEXT : UI_COLOR_MUTED), 0);
  }
  if (b->recipe_count > 1) {
    // tabs just shown or relabelled have no position until the layout runs
    lv_obj_update_layout(r.tabs);
    lv_obj_scroll_to_view(r.tab[selected], LV_ANIM_OFF);
  }

  const ui_recipe_t *rec = &b->recipes[selected];
  lv_label_set_text(r.single_recipe, rec->name);
  char text[24];
  ui_format_dose(text, sizeof(text), rec->dose);
  lv_label_set_text(r.dose, text);
  ui_format_yield(text, sizeof(text), rec->yield);
  lv_label_set_text(r.yield, text);
  char grind[16];
  ui_format_step(grind, sizeof(grind), rec->grind, rec->grind_limits.step);
  lv_label_set_text(r.grind, grind);
  ui_format_duration(text, sizeof(text), rec->time);
  lv_label_set_text(r.time, text);
}

void ui_show_ready(const ui_model_t *model) {
  update_status(model);
  update_bean(model);
  update_coffee(model); // last: positions the scale after the layout settled
  ui_load(r.screen);
}
