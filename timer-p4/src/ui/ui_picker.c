// "Which bean are you grinding?": the bags side by side, the one picked now marked, and
// with Open Beans at the end a card to scan a new bag.

#include <stdio.h>
#include <string.h>

#include "ui.h"
#include "ui_format.h"
#include "ui_parts.h"
#include "ui_screens.h"
#include "ui_theme.h"

#define CARD_WIDTH 226
#define BAG_HEIGHT 204

typedef struct {
  lv_obj_t *card, *bag, *photo, *fold, *mark, *check, *brand, *name, *recipes;
} bag_card_t;

static struct {
  lv_obj_t *screen;
  lv_obj_t *synced, *list, *empty, *scan;
  bag_card_t cards[UI_MAX_BEANS];
} p;

static ui_bean_cb_t bean_cb;

void ui_set_bean_cb(ui_bean_cb_t cb) {
  bean_cb = cb;
}

static void card_clicked(lv_event_t *e) {
  if (bean_cb) bean_cb((uint8_t)(uintptr_t)lv_event_get_user_data(e));
}

static void create_card(bag_card_t *c, uint8_t index) {
  c->card = ui_card(p.list, UI_COLOR_CARD, 20, 14);
  lv_obj_set_size(c->card, CARD_WIDTH, LV_PCT(100));
  lv_obj_set_style_border_color(c->card, lv_color_hex(UI_COLOR_CREMA), 0);
  lv_obj_set_clickable(c->card, true);
  lv_obj_set_snappable(c->card, true);
  lv_obj_add_event_cb(c->card, card_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)index);
  ui_flex(c->card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 6);

  // the bag photo, and until it's loaded the bag's colour with the folded top a shade darker
  c->bag = ui_card(c->card, UI_COLOR_LINE, 12, 0);
  lv_obj_set_size(c->bag, LV_PCT(100), BAG_HEIGHT);
  lv_obj_set_style_clip_corner(c->bag, true, 0);
  lv_obj_set_style_margin_bottom(c->bag, 8, 0);
  c->photo = lv_image_create(c->bag);
  lv_obj_set_size(c->photo, LV_PCT(100), LV_PCT(100));
  lv_image_set_inner_align(c->photo, LV_IMAGE_ALIGN_COVER);
  c->fold = ui_card(c->bag, 0x000000, 0, 0);
  lv_obj_set_style_bg_opa(c->fold, LV_OPA_20, 0);
  lv_obj_set_size(c->fold, LV_PCT(100), 30);
  c->mark = ui_label(c->bag, &font_icons_20, UI_COLOR_TEXT, UI_ICON_BEAN);
  lv_obj_set_style_text_opa(c->mark, LV_OPA_50, 0);
  lv_obj_align(c->mark, LV_ALIGN_CENTER, 0, 14);
  c->check = ui_card(c->bag, UI_COLOR_CREMA, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_size(c->check, 30, 30);
  lv_obj_align(c->check, LV_ALIGN_TOP_RIGHT, -8, 8);
  lv_obj_center(ui_label(c->check, &font_icons_20, UI_COLOR_BG, UI_ICON_CHECK));

  c->brand = ui_caption(c->card, "");
  lv_obj_set_width(c->brand, LV_PCT(100));
  lv_label_set_long_mode(c->brand, LV_LABEL_LONG_MODE_DOTS);
  c->name = ui_label(c->card, &font_inter_semibold_19, UI_COLOR_TEXT, "");
  lv_obj_set_size(c->name, LV_PCT(100), 52); // two lines at most
  lv_label_set_long_mode(c->name, LV_LABEL_LONG_MODE_DOTS);
  c->recipes = ui_label(c->card, &font_inter_medium_15, UI_COLOR_MUTED, "");
  lv_obj_set_width(c->recipes, LV_PCT(100));
  lv_label_set_long_mode(c->recipes, LV_LABEL_LONG_MODE_DOTS);
}

/** The last card in the row: scan a bag with the camera to add it. */
static void create_scan_card(void) {
  p.scan = ui_card(p.list, UI_COLOR_CARD, 20, 14);
  lv_obj_set_size(p.scan, CARD_WIDTH, LV_PCT(100));
  lv_obj_set_clickable(p.scan, true);
  lv_obj_set_snappable(p.scan, true);
  lv_obj_set_style_bg_color(p.scan, lv_color_hex(UI_COLOR_TILE), LV_STATE_PRESSED);
  lv_obj_add_event_cb(p.scan, ui_nav_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)UI_NAV_SCAN);
  ui_flex(p.scan, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 6);

  // where the bag photo is on the others: the camera in a crema ring
  lv_obj_t *tile = ui_card(p.scan, UI_COLOR_TILE, 12, 0);
  lv_obj_set_size(tile, LV_PCT(100), BAG_HEIGHT);
  lv_obj_set_style_margin_bottom(tile, 8, 0);
  lv_obj_t *ring = ui_card(tile, UI_COLOR_CREMA, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(ring, UI_OPA_TINT, 0);
  lv_obj_set_size(ring, 84, 84);
  lv_obj_center(ring);
  lv_obj_center(ui_label(ring, &font_icons_32, UI_COLOR_CREMA, UI_ICON_CAMERA));

  ui_caption(p.scan, "NEW BAG");
  lv_obj_t *name = ui_label(p.scan, &font_inter_semibold_19, UI_COLOR_TEXT, "Scan a new bag");
  lv_obj_set_size(name, LV_PCT(100), 52);
  lv_obj_t *hint = ui_label(p.scan, &font_inter_medium_15, UI_COLOR_MUTED, "Hold its label up to the screen");
  lv_obj_set_width(hint, LV_PCT(100));
}

void ui_picker_create(void) {
  p.screen = ui_screen_create();

  lv_obj_t *top = ui_box(p.screen);
  lv_obj_set_size(top, LV_PCT(100), 40);
  ui_flex(top, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 14);
  lv_obj_t *back = ui_card(top, UI_COLOR_CARD, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_size(back, 40, 40);
  lv_obj_set_ext_click_area(back, 12);
  lv_obj_set_clickable(back, true);
  lv_obj_add_event_cb(back, ui_nav_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)UI_NAV_BACK);
  lv_obj_center(ui_label(back, &font_icons_20, UI_COLOR_TEXT, UI_ICON_CHEVRON_LEFT));
  lv_obj_t *title = ui_label(top, &font_sg_semibold_26, UI_COLOR_TEXT, "Which bean are you grinding?");
  lv_obj_set_flex_grow(title, 1);
  p.synced = ui_label(top, &font_inter_medium_15, UI_COLOR_MUTED, "");

  // bags side by side, a part of the next one shows that the row scrolls
  p.list = ui_box(p.screen);
  lv_obj_set_width(p.list, LV_PCT(100));
  lv_obj_set_flex_grow(p.list, 1);
  lv_obj_set_scrollable(p.list, true);
  lv_obj_set_clickable(p.list, true); // a drag between the cards scrolls too
  lv_obj_set_scroll_dir(p.list, LV_DIR_HOR);
  lv_obj_set_scroll_snap_x(p.list, LV_SCROLL_SNAP_START);
  lv_obj_set_scrollbar_mode(p.list, LV_SCROLLBAR_MODE_OFF);
  ui_flex(p.list, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 14);
  for (uint8_t i = 0; i < UI_MAX_BEANS; i++) create_card(&p.cards[i], i);
  create_scan_card();

  // without bags, next to the scan card
  p.empty = ui_label(p.list, &font_inter_semibold_19, UI_COLOR_MUTED, "");
  lv_obj_set_width(p.empty, 420);
  lv_obj_set_style_text_line_space(p.empty, 6, 0);
  lv_obj_set_style_margin_top(p.empty, 150, 0);
  lv_obj_set_style_margin_left(p.empty, 16, 0);
  lv_obj_set_snappable(p.empty, false); // a swipe mustn't snap the card out of view
}

/** "3 recipes · Espresso", "V60 · Filter": what the bean's recipes are for. */
static void describe_recipes(char *out, size_t size, const ui_bean_t *b) {
  if (b->recipe_count == 0) {
    snprintf(out, size, "No recipes yet");
    return;
  }
  // the styles in recipe order, each once
  char styles[64] = "";
  for (uint8_t i = 0; i < b->recipe_count; i++) {
    const char *style = b->recipes[i].style;
    if (!style[0]) continue;
    bool seen = false;
    for (uint8_t j = 0; j < i && !seen; j++) seen = strcmp(b->recipes[j].style, style) == 0;
    if (seen) continue;
    size_t len = strlen(styles);
    snprintf(styles + len, sizeof(styles) - len, "%s%s", len ? ", " : "", style);
  }
  const char *dot = styles[0] ? "  \xC2\xB7  " : "";
  if (b->recipe_count == 1) {
    snprintf(out, size, "%s%s%s", b->recipes[0].name, dot, styles);
  } else {
    snprintf(out, size, "%u recipes%s%s", (unsigned)b->recipe_count, dot, styles);
  }
}

void ui_show_picker(const ui_model_t *m, const ui_bean_t *beans, uint8_t count, int current, const char *synced) {
  if (count > UI_MAX_BEANS) count = UI_MAX_BEANS;
  bool local = m->source == UI_BEANS_LOCAL;
  lv_label_set_text(p.synced, synced ? synced : "");
  ui_hide(p.scan, local); // only Open Beans reads labels
  ui_hide(p.empty, count != 0);
  if (local) {
    lv_label_set_text_fmt(p.empty, "No bags on the display yet.\n\nAdd them on the web page:\nhttp://%s", m->web_address);
  } else {
    lv_label_set_text(p.empty, "No open bags in Open Beans yet.\n\nScan one here, or add it in the app: it shows up "
                               "here within a minute.");
  }
  for (uint8_t i = 0; i < UI_MAX_BEANS; i++) {
    bag_card_t *c = &p.cards[i];
    ui_hide(c->card, i >= count);
    if (i >= count) continue;
    const ui_bean_t *b = &beans[i];
    char text[96];
    ui_format_upper(text, sizeof(text), b->brand);
    lv_label_set_text(c->brand, text);
    lv_label_set_text(c->name, b->name);
    describe_recipes(text, sizeof(text), b);
    lv_label_set_text(c->recipes, text);
    // behind a photo the bag's colour would show as a seam where the scaled photo ends
    lv_obj_set_style_bg_color(c->bag, lv_color_hex(b->photo ? UI_COLOR_LINE : b->bag_color), 0);
    ui_hide(c->photo, b->photo == NULL);
    ui_hide(c->fold, b->photo != NULL);
    ui_hide(c->mark, b->photo != NULL);
    if (b->photo) lv_image_set_src(c->photo, b->photo);
    bool picked = (int)i == current;
    ui_hide(c->check, !picked);
    lv_obj_set_style_border_width(c->card, picked ? 3 : 0, 0);
  }
  ui_load(p.screen);
  // the bean picked now in view, the others reachable by swiping
  if (current >= 0 && current < count) {
    lv_obj_update_layout(p.screen);
    lv_obj_scroll_to_view(p.cards[current].card, LV_ANIM_OFF);
  } else {
    lv_obj_scroll_to_x(p.list, 0, LV_ANIM_OFF);
  }
}
