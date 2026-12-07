// Bean widget: the bean being ground and its recipes; a tap on the bean opens the picker,
// a tab picks a recipe. Without beans to pick it leaves the slot empty: the coffee card
// takes the whole width and, for the beans stored on the display, the corner says where
// to add them.

#include <stdio.h>
#include <string.h>

#include "ui.h"
#include "ui_format.h"
#include "ui_parts.h"
#include "ui_screens.h"
#include "ui_theme.h"
#include "ui_widget.h"

static struct {
  lv_obj_t *bag, *photo, *brand, *name, *single_recipe;
  lv_obj_t *tabs, *tab[UI_MAX_RECIPES], *tab_label[UI_MAX_RECIPES];
  lv_obj_t *recipe_grid, *dose, *yield, *grind, *time;
  lv_obj_t *adjust, *no_bean;
  lv_obj_t *fade_left, *fade_right; // over the tab strip's edges where a tab is cut off
  lv_obj_t *hint, *hint_address; // where to add beans, while the display has none
  // what the tab strip was last scrolled for (the bag, its recipes' names, the selected
  // one): it's scrolled again only when that changes, so a strip swiped by hand stays
  bool scrolled;
  uint32_t scrolled_for;
} r;

// FNV-1a over a string, the terminating 0 included so "ab","c" differs from "a","bc"
static uint32_t hash_text(uint32_t h, const char *text) {
  do {
    h = (h ^ (uint8_t)*text) * 16777619u;
  } while (*text++);
  return h;
}

static ui_recipe_cb_t recipe_cb;

void ui_set_recipe_cb(ui_recipe_cb_t cb) {
  recipe_cb = cb;
}

// a fade over each edge of the tab strip where tabs go on beyond it, so a tab cut off there
// reads as "swipe for more"
static void update_fades(void) {
  ui_hide(r.fade_left, lv_obj_get_scroll_left(r.tabs) <= 0);
  ui_hide(r.fade_right, lv_obj_get_scroll_right(r.tabs) <= 0);
}

static void tabs_scrolled(lv_event_t *e) {
  (void)e;
  update_fades();
}

#define TABS_PAD 4    // the strip's padding
#define FADE_WIDTH 28 // over the padding and the edge of the tabs
#define TAB_HEIGHT 36
#define TAB_TEXT_MAX 136

static lv_obj_t *create_fade(bool left) {
  // floating: stays over the edge while the tabs scroll, outside the layout; not
  // clickable, so a tap goes to the tab under it
  lv_obj_t *fade = ui_box(r.tabs);
  lv_obj_set_floating(fade, true);
  // the strip's full height: a floating child's percentages and alignment go by the content
  // area, inside the padding
  lv_obj_set_size(fade, FADE_WIDTH, TAB_HEIGHT + 2 * TABS_PAD);
  // the strip's radius, so the fade's opaque side follows its rounded corners
  lv_obj_set_style_radius(fade, 12, 0);
  lv_obj_set_style_bg_opa(fade, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(fade, lv_color_hex(UI_COLOR_TILE), 0);
  lv_obj_set_style_bg_grad_color(fade, lv_color_hex(UI_COLOR_TILE), 0);
  lv_obj_set_style_bg_grad_dir(fade, LV_GRAD_DIR_HOR, 0);
  lv_obj_set_style_bg_main_opa(fade, left ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_grad_opa(fade, left ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
  ui_hide(fade, true);
  return fade;
}

static void tab_clicked(lv_event_t *e) {
  uint8_t index = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
  if (recipe_cb) recipe_cb(index);
}

/** No beans stored on the display yet: next to the temperature, where to add them. */
static void create_hint(lv_obj_t *corner) {
  r.hint = ui_box(corner);
  lv_obj_set_width(r.hint, LV_PCT(100));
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

static void create(lv_obj_t *slot, lv_obj_t *corner) {
  r.scrolled = false; // a new strip starts at the start: scroll it for the pick again
  create_hint(corner);

  lv_obj_t *card = ui_card(slot, UI_COLOR_CARD, 20, 18);
  lv_obj_set_size(card, LV_PCT(100), LV_PCT(100));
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
  r.tabs = ui_card(card, UI_COLOR_TILE, 12, TABS_PAD);
  // a tab swiped against an edge stays inside the strip's rounded corners
  lv_obj_set_style_clip_corner(r.tabs, true, 0);
  lv_obj_set_width(r.tabs, LV_PCT(100));
  lv_obj_set_scrollable(r.tabs, true);
  lv_obj_set_clickable(r.tabs, true); // a drag between the tabs scrolls too
  lv_obj_set_scroll_dir(r.tabs, LV_DIR_HOR);
  lv_obj_set_scrollbar_mode(r.tabs, LV_SCROLLBAR_MODE_OFF);
  ui_flex(r.tabs, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 4);
  for (uint8_t i = 0; i < UI_MAX_RECIPES; i++) {
    lv_obj_t *tab = ui_card(r.tabs, UI_COLOR_RAISED, 9, 0);
    lv_obj_set_height(tab, TAB_HEIGHT);
    lv_obj_set_style_pad_hor(tab, 12, 0);
    lv_obj_set_clickable(tab, true);
    lv_obj_add_event_cb(tab, tab_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    lv_obj_t *label = ui_label(tab, &font_inter_semibold_14, UI_COLOR_MUTED, "");
    // one line: a sized label cuts a long name off with dots, see set_tab_text
    lv_obj_set_height(label, lv_font_get_line_height(&font_inter_semibold_14));
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_center(label);
    r.tab[i] = tab;
    r.tab_label[i] = label;
  }
  // the fades cover the padding too, up to the strip's edge
  r.fade_left = create_fade(true);
  lv_obj_align(r.fade_left, LV_ALIGN_LEFT_MID, -TABS_PAD, 0);
  r.fade_right = create_fade(false);
  lv_obj_align(r.fade_right, LV_ALIGN_RIGHT_MID, TABS_PAD, 0);
  lv_obj_add_event_cb(r.tabs, tabs_scrolled, LV_EVENT_SCROLL, NULL);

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
    *values[i] = ui_value_tile(r.recipe_grid, captions[i], &font_sg_semibold_26, 8);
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

/** A tab's name, as wide as it is up to TAB_TEXT_MAX, then cut off with dots. A label only
 *  dots what doesn't fit its own size: with its width from the text it would wrap instead. */
static void set_tab_text(lv_obj_t *label, const char *text) {
  lv_point_t size;
  lv_text_get_size(&size, text, &font_inter_semibold_14, lv_obj_get_style_text_letter_space(label, 0), 0,
                   LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  lv_obj_set_width(label, size.x < TAB_TEXT_MAX ? size.x : TAB_TEXT_MAX);
  lv_label_set_text(label, text);
}

static bool update(const ui_model_t *m) {
  bool local = m->source == UI_BEANS_LOCAL;
  if (!m->beans) {
    // nothing to pick: the coffee card takes the whole width, with where to add beans
    ui_hide(r.hint, !local);
    lv_label_set_text_fmt(r.hint_address, "http://%s", m->web_address);
    return false;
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
    return true;
  }
  char brand[sizeof(b->brand)];
  ui_format_upper(brand, sizeof(brand), b->brand);
  lv_label_set_text(r.brand, brand);
  lv_label_set_text(r.name, b->name);
  lv_obj_set_style_bg_color(r.bag, lv_color_hex(b->photo ? UI_COLOR_LINE : b->bag_color), 0);
  ui_hide(r.photo, b->photo == NULL);
  if (b->photo) lv_image_set_src(r.photo, b->photo);
  if (!has) return true;

  uint8_t selected = m->recipe < b->recipe_count ? m->recipe : 0;
  for (uint8_t t = 0; t < UI_MAX_RECIPES; t++) {
    ui_hide(r.tab[t], t >= b->recipe_count);
    if (t >= b->recipe_count) continue;
    bool on = t == selected;
    set_tab_text(r.tab_label[t], b->recipes[t].name);
    lv_obj_set_style_bg_opa(r.tab[t], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_color(r.tab_label[t], lv_color_hex(on ? UI_COLOR_TEXT : UI_COLOR_MUTED), 0);
  }
  uint32_t scroll_key = hash_text(hash_text(2166136261u, b->brand), b->name);
  for (uint8_t t = 0; t < b->recipe_count; t++) scroll_key = hash_text(scroll_key, b->recipes[t].name);
  scroll_key = (scroll_key ^ selected) * 16777619u;
  if (b->recipe_count > 1 && (!r.scrolled || scroll_key != r.scrolled_for)) {
    r.scrolled = true;
    r.scrolled_for = scroll_key;
    // tabs just shown or relabelled have no position until the layout runs
    lv_obj_update_layout(r.tabs);
    // stay at the start while the selected tab fits from there; a tab further right goes to
    // the left, just after the fade, which shows the end of the tab before it, and a tab cut
    // off is the next one at the right (the last tab can only go as far as the right edge)
    lv_obj_t *tab = r.tab[selected];
    int32_t x = lv_obj_get_x(tab);
    // with tabs after it, the right fade covers the end of the visible part
    int32_t room = lv_obj_get_content_width(r.tabs) - (selected + 1 < b->recipe_count ? FADE_WIDTH - TABS_PAD : 0);
    bool fits = x + lv_obj_get_width(tab) <= room;
    lv_obj_scroll_to_x(r.tabs, fits ? 0 : x - (FADE_WIDTH - TABS_PAD), LV_ANIM_OFF);
  }
  if (b->recipe_count > 1) update_fades(); // tabs relabelled or shown change what's cut off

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
  return true;
}

const ui_widget_t ui_widget_bean = {
    .id = UI_WIDGET_BEAN,
    .key = "bean",
    .name = "Bean",
    .create = create,
    .update = update,
};
