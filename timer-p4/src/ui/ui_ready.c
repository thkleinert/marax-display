// Ready screen: the machine on the left (coffee temperature against the brew range,
// steam, the last shot), a widget on the right (ui_widget.h): the bean being ground and its
// recipe, the shots, or the clock. When the widget has nothing to show, the coffee card
// takes the whole width, with the default zone and the widget's corner.

#include <stdio.h>
#include <string.h>

#include "../shot_rules.h"
#include "ui.h"
#include "ui_format.h"
#include "ui_parts.h"
#include "ui_screens.h"
#include "ui_theme.h"
#include "ui_widget.h"

#define SLOT_WIDTH 300

static struct {
  lv_obj_t *screen;
  ui_topbar_t bar;
  ui_scale_t scale;
  lv_obj_t *temp;
  lv_obj_t *card, *top, *tiles;                  // the coffee card while ready
  lv_obj_t *waiting, *big, *hint_icon, *hint; // ...and while something holds the shot back, see waiting()
  lv_obj_t *steam, *last_shot, *today, *zone;
  lv_obj_t *slot, *corner; // the widget's, see ui_widget.h
  const ui_widget_t *widget; // the one built in them, NULL before the first
  int32_t press_x;           // where the last press on the coffee card started, screen x
} r;

static ui_widget_cb_t widget_cb;

void ui_set_widget_cb(ui_widget_cb_t cb) {
  widget_cb = cb;
}

/** A sideways swipe asks for the next or the previous widget. */
static void swipe_widget(void) {
  lv_indev_t *indev = lv_indev_active();
  lv_dir_t dir = indev ? lv_indev_get_gesture_dir(indev) : LV_DIR_NONE;
  if (!r.widget || (dir != LV_DIR_LEFT && dir != LV_DIR_RIGHT)) return;
  lv_indev_wait_release(indev); // the swipe is no tap on what it started on
  int step = dir == LV_DIR_LEFT ? 1 : UI_WIDGET_COUNT - 1;
  if (widget_cb) widget_cb((ui_widget_id_t)((r.widget->id + step) % UI_WIDGET_COUNT));
}

// a swipe over the widget's slot
static void slot_gesture(lv_event_t *e) {
  swipe_widget();
}

// While the widget hides its slot, the coffee card has the whole width: a swipe that
// starts where the slot would be (the right part, under the corner) still switches, so
// no widget can leave Ready without a way back. The card has no taps of its own.
static void coffee_pressed(lv_event_t *e) {
  lv_point_t point;
  lv_indev_get_point(lv_indev_active(), &point);
  r.press_x = point.x;
}

static void coffee_gesture(lv_event_t *e) {
  if (!lv_obj_is_hidden(r.slot)) return;
  // where the widget's corner is, also while it's hidden over the large temperature
  lv_obj_t *card = lv_event_get_current_target(e);
  lv_area_t area;
  lv_obj_get_content_coords(card, &area);
  if (r.press_x >= area.x2 + 1 - SLOT_WIDTH) swipe_widget();
}

static void create_coffee_card(lv_obj_t *parent) {
  lv_obj_t *card = r.card = ui_card(parent, UI_COLOR_CARD, 20, 0);
  lv_obj_set_style_border_width(card, 2, 0);
  lv_obj_set_style_border_color(card, lv_color_hex(UI_COLOR_CARD), 0);
  lv_obj_set_style_pad_hor(card, 26, 0);
  lv_obj_set_style_pad_ver(card, 22, 0);
  lv_obj_set_height(card, LV_PCT(100));
  lv_obj_set_flex_grow(card, 1);
  ui_flex(card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, 0);
  lv_obj_set_clickable(card, true); // for the swipe, see coffee_gesture
  lv_obj_set_gesture_bubble(card, false);
  lv_obj_add_event_cb(card, coffee_pressed, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(card, coffee_gesture, LV_EVENT_GESTURE, NULL);

  lv_obj_t *top = r.top = ui_box(card);
  ui_flex(top, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 10);
  ui_caption(top, "COFFEE");
  lv_obj_t *row = ui_box(top);
  ui_flex(row, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 8);
  r.temp = ui_label(row, &font_sg_digits_156, UI_COLOR_TEXT, "");
  lv_obj_set_style_text_letter_space(r.temp, -4, 0);
  lv_obj_t *unit = ui_label(row, &font_sg_medium_40, UI_COLOR_MUTED, "\xC2\xB0" "C");
  lv_obj_set_style_margin_top(unit, 6, 0);

  // settling, preparing, no water: the temperature large in the middle and what it's doing
  r.waiting = ui_box(card);
  lv_obj_set_width(r.waiting, LV_PCT(100));
  lv_obj_set_flex_grow(r.waiting, 1);
  ui_flex(r.waiting, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, 14);
  lv_obj_t *big_row = ui_box(r.waiting);
  ui_flex(big_row, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, 8);
  r.big = ui_label(big_row, &font_sg_digits_156, UI_COLOR_TEXT, "");
  lv_obj_set_style_text_letter_space(r.big, -4, 0);
  lv_obj_t *big_unit = ui_label(big_row, &font_sg_medium_40, UI_COLOR_MUTED, "\xC2\xB0" "C");
  lv_obj_set_style_margin_top(big_unit, 6, 0);
  lv_obj_t *line = ui_box(r.waiting);
  lv_obj_set_width(line, LV_PCT(100));
  ui_flex(line, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, 8);
  r.hint_icon = ui_label(line, &font_icons_20, UI_COLOR_READY, UI_ICON_CHECK);
  r.hint = ui_label(line, &font_inter_semibold_19, UI_COLOR_MUTED, "");
  lv_label_set_long_mode(r.hint, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_style_text_align(r.hint, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_max_width(r.hint, LV_PCT(100), 0);
  lv_obj_set_style_margin_bottom(r.waiting, 18, 0);

  ui_scale_create(&r.scale, card);

  lv_obj_t *tiles = r.tiles = ui_box(card);
  lv_obj_set_width(tiles, LV_PCT(100));
  ui_flex(tiles, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 12);
  r.steam = ui_value_tile(tiles, "STEAM", &font_sg_semibold_30, 12);
  r.last_shot = ui_value_tile(tiles, "LAST SHOT", &font_sg_semibold_30, 12);
  r.today = ui_value_tile(tiles, "TODAY", &font_sg_semibold_30, 12);
  r.zone = ui_value_tile(tiles, "TARGET", &font_sg_semibold_30, 12); // only without beans
  shot_target_t zone = shot_target_for(0);
  lv_label_set_text_fmt(r.zone, "%d\xE2\x80\x93%d s", zone.min, zone.max);
  lv_obj_set_flex_grow(lv_obj_get_parent(r.steam), 1);
  lv_obj_set_flex_grow(lv_obj_get_parent(r.last_shot), 1);
  lv_obj_set_flex_grow(lv_obj_get_parent(r.today), 1);
  lv_obj_set_flex_grow(lv_obj_get_parent(r.zone), 1);

  // the widget's corner, while the coffee card has the whole width
  r.corner = ui_box(card);
  lv_obj_set_floating(r.corner, true);
  lv_obj_set_width(r.corner, SLOT_WIDTH);
  lv_obj_align(r.corner, LV_ALIGN_TOP_RIGHT, 0, 4);
}

void ui_ready_create(void) {
  r.screen = ui_screen_create();
  ui_topbar_create(&r.bar, r.screen);
  lv_obj_t *body = ui_box(r.screen);
  lv_obj_set_width(body, LV_PCT(100));
  lv_obj_set_flex_grow(body, 1);
  ui_flex(body, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 16);
  create_coffee_card(body);
  r.slot = ui_box(body);
  lv_obj_set_size(r.slot, SLOT_WIDTH, LV_PCT(100));
  lv_obj_set_clickable(r.slot, true); // a press anywhere on the widget can start a swipe
  lv_obj_set_gesture_bubble(r.slot, false);
  lv_obj_add_event_cb(r.slot, slot_gesture, LV_EVENT_GESTURE, NULL);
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

/**
 * Settling, preparing or heating: something holds the next shot back, so the coffee card,
 * tinted like the pill, shows only the temperature, large, and what it's doing, and the
 * widget stays usable. REFILL WATER has the whole screen (ui_no_water.c).
 * After a shot the coffee temperature first rises, then falls and may dip below the range
 * before it finds back, so settling has waves, not an arrow. Back at READY the card has its
 * caption and tiles again, and that change says a shot can go.
 */
static bool waiting(const ui_model_t *m) {
  return m->status == UI_STATUS_COOLING || m->status == UI_STATUS_PREPARING || m->status == UI_STATUS_HEATING;
}

// PREPARING: amber like FLUSH FIRST, each of coffee and steam green once it's there
static uint32_t update_waiting(const ui_model_t *m) {
  bool settling = m->status == UI_STATUS_COOLING, preparing = m->status == UI_STATUS_PREPARING;
  bool coffee_there = m->hx_temp >= m->brew_min && m->hx_temp <= m->brew_max;
  bool steam_there = m->steam_temp >= m->steam_min;
  // settling in the range because steam is still below its minimum (after a shot or a refill)
  bool steam_missing = settling && m->steam_min > 0 && !steam_there;
  uint32_t color = settling    ? ui_settling_color(m)
                   : preparing ? (coffee_there ? UI_COLOR_READY : UI_COLOR_HEAT)
                               : UI_COLOR_HEAT;
  lv_label_set_text_fmt(r.big, "%d", m->hx_temp);
  lv_obj_set_style_text_color(r.big, lv_color_hex(color), 0);
  ui_hide(r.hint_icon, !(preparing && steam_there));
  if (preparing && steam_there) {
    lv_label_set_text_fmt(r.hint, "Steam %d \xC2\xB0" "C, ready", m->steam_temp);
  } else if (preparing || steam_missing) {
    lv_label_set_text_fmt(r.hint, "Steam %d \xC2\xB0" "C, heating to %d \xC2\xB0" "C", m->steam_temp, m->steam_min);
  } else {
    lv_label_set_text(r.hint, settling ? "Steadying for the next shot" : "Heating up to the brew range");
  }
  uint32_t hint_color = steam_missing ? UI_COLOR_HEAT
                        : !preparing  ? UI_COLOR_MUTED
                        : steam_there ? UI_COLOR_READY
                                      : UI_COLOR_HEAT;
  lv_obj_set_style_text_color(r.hint, lv_color_hex(hint_color), 0);
  ui_scale_update(&r.scale, m, color);
  // the card tinted like the pill: not now, at a glance
  return settling ? ui_settling_color(m) : UI_COLOR_HEAT;
}

static void tint_card(bool on, uint32_t color) {
  lv_color_t card = lv_color_hex(UI_COLOR_CARD), tint = lv_color_hex(color);
  lv_obj_set_style_bg_color(r.card, on ? lv_color_mix(tint, card, 26) : card, 0);
  lv_obj_set_style_border_color(r.card, on ? lv_color_mix(tint, card, 90) : card, 0);
}

static void update_coffee(const ui_model_t *m) {
  bool wait = waiting(m);
  ui_hide(r.top, wait);
  ui_hide(r.tiles, wait);
  ui_hide(r.waiting, !wait);
  // the widget's corner would sit over the large temperature on a card of the whole width
  ui_hide(r.corner, wait || !lv_obj_is_hidden(r.slot));
  if (wait) {
    tint_card(true, update_waiting(m));
    return;
  }
  tint_card(false, 0);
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
  // with a steam minimum set: green once steam has reached it, amber until then
  uint32_t steam_color = UI_COLOR_TEXT;
  if (valid && m->steam_min > 0) steam_color = m->steam_temp >= m->steam_min ? UI_COLOR_READY : UI_COLOR_HEAT;
  lv_obj_set_style_text_color(r.steam, lv_color_hex(steam_color), 0);
  char text[16];
  if (m->last_shot > 0) {
    ui_format_duration(text, sizeof(text), m->last_shot);
  } else {
    snprintf(text, sizeof(text), "--");
  }
  lv_label_set_text(r.last_shot, text);
  lv_label_set_text_fmt(r.today, "%u", (unsigned)m->shots_today);
}

static void update_widget(const ui_model_t *m) {
  const ui_widget_t *widget = ui_widget_get(m->widget);
  if (widget != r.widget) {
    lv_obj_clean(r.slot);
    lv_obj_clean(r.corner);
    r.widget = widget;
    widget->create(r.slot, r.corner);
  }
  bool shown = widget->update(m);
  ui_hide(r.slot, !shown);
  ui_hide(r.corner, shown);
  ui_hide(lv_obj_get_parent(r.zone), shown); // the default zone, when there's room for it
}

void ui_show_ready(const ui_model_t *model) {
  update_status(model);
  update_widget(model);
  update_coffee(model); // last: positions the scale after the layout settled
  ui_load(r.screen);
}
