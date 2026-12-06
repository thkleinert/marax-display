// Recipe editor: the current recipe's four values with − and + in the steps of its Open
// Beans template (or the display's own steps for its stored beans), changed values
// marked with what they were.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ui.h"
#include "ui_format.h"
#include "ui_parts.h"
#include "ui_screens.h"
#include "ui_theme.h"

enum { F_DOSE, F_YIELD, F_GRIND, F_TIME, F_COUNT };

typedef struct {
  lv_obj_t *card, *was, *value, *unit, *minus, *plus;
} stepper_t;

static struct {
  lv_obj_t *screen;
  lv_obj_t *bean, *recipe, *ratio;
  stepper_t steppers[F_COUNT];
  lv_obj_t *status, *save, *save_text;
  ui_recipe_t original, edited;
  ui_save_state_t state;
  bool saved; // the last save went through and nothing changed since
  bool local; // saved on the display, not in Open Beans
} ed;

static ui_save_cb_t save_cb;

void ui_set_save_cb(ui_save_cb_t cb) {
  save_cb = cb;
}

static const ui_limits_t *limits_of(const ui_recipe_t *r, int field) {
  switch (field) {
  case F_DOSE: return &r->dose_limits;
  case F_YIELD: return &r->yield_limits;
  case F_GRIND: return &r->grind_limits;
  default: return &r->time_limits;
  }
}

static float value_of(const ui_recipe_t *r, int field) {
  switch (field) {
  case F_DOSE: return r->dose;
  case F_YIELD: return r->yield;
  case F_GRIND: return r->grind;
  default: return (float)r->time;
  }
}

static void set_value(ui_recipe_t *r, int field, float v) {
  switch (field) {
  case F_DOSE: r->dose = v; break;
  case F_YIELD: r->yield = v; break;
  case F_GRIND: r->grind = v; break;
  default: r->time = (int)lroundf(v); break;
  }
}

/** Value and unit as the steppers show them, "18.0" "g", "3:00" "". */
static void format_value(int field, const ui_recipe_t *r, float v, char *value, size_t size, const char **unit) {
  char text[24];
  switch (field) {
  case F_DOSE:
    ui_format_decimal(value, size, v);
    *unit = "g";
    return;
  case F_YIELD:
    ui_format_yield(text, sizeof(text), v);
    text[strlen(text) - 2] = '\0'; // without " g"
    snprintf(value, size, "%s", text);
    *unit = "g";
    return;
  case F_GRIND:
    ui_format_step(value, size, v, r->grind_limits.step);
    *unit = "";
    return;
  default:
    ui_format_duration(text, sizeof(text), (int)lroundf(v));
    // "28 s" splits into number and unit, "3:00" stays whole
    char *space = strchr(text, ' ');
    if (space) *space = '\0';
    snprintf(value, size, "%s", text);
    *unit = space ? "s" : "";
    return;
  }
}

/** A value can be stepped only within a template's limits; without one it stays as it is. */
static bool editable(const ui_limits_t *lim) {
  return lim->step > 0 && lim->max > lim->min;
}

static bool same_recipe(const ui_recipe_t *a, const ui_recipe_t *b) {
  if (strcmp(a->name, b->name) != 0 || strcmp(a->style, b->style) != 0) return false;
  for (int f = 0; f < F_COUNT; f++) {
    if (value_of(a, f) != value_of(b, f)) return false;
  }
  return true;
}

static bool changed(int field) {
  const ui_limits_t *lim = limits_of(&ed.original, field);
  return fabsf(value_of(&ed.edited, field) - value_of(&ed.original, field)) > lim->step / 4;
}

static void update(void) {
  bool any = false;
  for (int f = 0; f < F_COUNT; f++) {
    stepper_t *s = &ed.steppers[f];
    const ui_limits_t *lim = limits_of(&ed.original, f);
    float v = value_of(&ed.edited, f);
    char value[24];
    const char *unit;
    format_value(f, &ed.edited, v, value, sizeof(value), &unit);
    lv_label_set_text(s->value, value);
    lv_label_set_text(s->unit, unit);
    bool c = changed(f);
    any |= c;
    lv_obj_set_style_text_color(s->value, lv_color_hex(c ? UI_COLOR_CREMA : UI_COLOR_TEXT), 0);
    ui_hide(s->was, !c);
    if (c) {
      format_value(f, &ed.original, value_of(&ed.original, f), value, sizeof(value), &unit);
      lv_label_set_text_fmt(s->was, "was %s%s%s", value, unit[0] ? " " : "", unit);
    }
    // a button at its end of the range fades and stops
    // (both, without a template's limits)
    float slack = lim->step / 4;
    bool can = editable(lim);
    bool at_min = !can || v <= lim->min + slack, at_max = !can || v >= lim->max - slack;
    lv_obj_set_style_opa(s->minus, at_min ? LV_OPA_30 : LV_OPA_COVER, 0);
    lv_obj_set_style_opa(s->plus, at_max ? LV_OPA_30 : LV_OPA_COVER, 0);
  }

  char ratio[24] = "";
  if (ed.edited.dose > 0) ui_format_decimal(ratio, sizeof(ratio), ed.edited.yield / ed.edited.dose);
  lv_label_set_text_fmt(ed.ratio, "Ratio 1 : %s", ratio);

  bool busy = ed.state == UI_SAVE_BUSY;
  bool enabled = any && !busy;
  lv_obj_set_style_opa(ed.save, enabled || busy ? LV_OPA_COVER : LV_OPA_40, 0);
  lv_label_set_text(ed.save_text, busy ? "Saving\xE2\x80\xA6" : "Save");
  switch (ed.state) {
  case UI_SAVE_FAILED:
    lv_label_set_text(ed.status, ed.local ? "Couldn't save it on the display. Your changes are still here, try again."
                                          : "Couldn't reach Open Beans. Your changes are still here, try again.");
    lv_obj_set_style_text_color(ed.status, lv_color_hex(UI_COLOR_HEAT), 0);
    break;
  default:
    if (ed.local) {
      lv_label_set_text(ed.status, any ? "Saves the recipe on the display" : ed.saved ? "Saved" : "Nothing changed yet");
    } else {
      lv_label_set_text(ed.status, any        ? "Saves to the recipe in Open Beans"
                                   : ed.saved ? "Saved to Open Beans"
                                              : "Nothing changed yet");
    }
    lv_obj_set_style_text_color(ed.status, lv_color_hex(UI_COLOR_MUTED), 0);
    break;
  }
}

static void step_clicked(lv_event_t *e) {
  if (ed.state == UI_SAVE_BUSY) return;
  intptr_t data = (intptr_t)lv_event_get_user_data(e);
  int field = (int)(data / 2), dir = data % 2 ? 1 : -1;
  const ui_limits_t *lim = limits_of(&ed.original, field);
  if (!editable(lim)) return;
  float v = value_of(&ed.edited, field) + dir * lim->step;
  // back onto the template's steps, then into its range
  v = lim->min + roundf((v - lim->min) / lim->step) * lim->step;
  if (v < lim->min) v = lim->min;
  if (v > lim->max) v = lim->max;
  set_value(&ed.edited, field, v);
  ed.saved = false;
  if (ed.state == UI_SAVE_FAILED) ed.state = UI_SAVE_IDLE;
  update();
}

static void save_clicked(lv_event_t *e) {
  if (ed.state == UI_SAVE_BUSY) return;
  bool any = false;
  for (int f = 0; f < F_COUNT; f++) any |= changed(f);
  if (!any || !save_cb) return;
  // busy right away, so a second tap can't save twice before the firmware answers
  ed.state = UI_SAVE_BUSY;
  update();
  save_cb(&ed.edited);
}

static lv_obj_t *step_button(lv_obj_t *parent, const char *icon, intptr_t data) {
  lv_obj_t *button = ui_card(parent, UI_COLOR_RAISED, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_size(button, 64, 64);
  lv_obj_set_clickable(button, true);
  lv_obj_set_ext_click_area(button, 8);
  // holding a button keeps stepping
  lv_obj_add_event_cb(button, step_clicked, LV_EVENT_SHORT_CLICKED, (void *)data);
  lv_obj_add_event_cb(button, step_clicked, LV_EVENT_LONG_PRESSED_REPEAT, (void *)data);
  lv_obj_set_style_bg_color(button, lv_color_hex(UI_COLOR_LINE), LV_STATE_PRESSED);
  lv_obj_center(ui_label(button, &font_icons_32, UI_COLOR_TEXT, icon));
  return button;
}

static void create_stepper(lv_obj_t *grid, int field, const char *caption) {
  stepper_t *s = &ed.steppers[field];
  s->card = ui_card(grid, UI_COLOR_CARD, 20, 0);
  lv_obj_set_grid_cell(s->card, LV_GRID_ALIGN_STRETCH, field % 2, 1, LV_GRID_ALIGN_STRETCH, field / 2, 1);
  lv_obj_set_style_pad_hor(s->card, 16, 0);
  lv_obj_set_style_pad_ver(s->card, 14, 0);
  ui_flex(s->card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, 0);

  lv_obj_t *head = ui_box(s->card);
  lv_obj_set_width(head, LV_PCT(100));
  ui_flex(head, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, 0);
  ui_caption(head, caption);
  s->was = ui_label(head, &font_inter_semibold_12, UI_COLOR_MUTED, "");

  lv_obj_t *row = ui_box(s->card);
  lv_obj_set_width(row, LV_PCT(100));
  ui_flex(row, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, 0);
  s->minus = step_button(row, UI_ICON_MINUS, field * 2);
  lv_obj_t *value = ui_box(row);
  ui_flex(value, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, 6);
  s->value = ui_label(value, &font_sg_digits_64, UI_COLOR_TEXT, "");
  lv_obj_set_style_text_letter_space(s->value, -1, 0);
  s->unit = ui_label(value, &font_sg_semibold_26, UI_COLOR_MUTED, "");
  lv_obj_set_style_margin_bottom(s->unit, 10, 0);
  s->plus = step_button(row, UI_ICON_PLUS, field * 2 + 1);
}

void ui_editor_create(void) {
  ed.screen = ui_screen_create();

  lv_obj_t *top = ui_box(ed.screen);
  lv_obj_set_size(top, LV_PCT(100), 44);
  ui_flex(top, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 14);
  lv_obj_t *back = ui_card(top, UI_COLOR_CARD, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_size(back, 40, 40);
  lv_obj_set_ext_click_area(back, 12);
  lv_obj_set_clickable(back, true);
  lv_obj_add_event_cb(back, ui_nav_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)UI_NAV_BACK);
  lv_obj_center(ui_label(back, &font_icons_20, UI_COLOR_TEXT, UI_ICON_CHEVRON_LEFT));
  lv_obj_t *names = ui_box(top);
  lv_obj_set_flex_grow(names, 1);
  ui_flex(names, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, 2);
  ed.bean = ui_caption(names, "");
  ed.recipe = ui_label(names, &font_sg_semibold_26, UI_COLOR_TEXT, "");
  ed.ratio = ui_label(top, &font_inter_semibold_19, UI_COLOR_MUTED, "");

  static const int32_t cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static const int32_t rows[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  lv_obj_t *grid = ui_box(ed.screen);
  lv_obj_set_width(grid, LV_PCT(100));
  lv_obj_set_flex_grow(grid, 1);
  lv_obj_set_grid_dsc_array(grid, cols, rows);
  lv_obj_set_style_pad_row(grid, 12, 0);
  lv_obj_set_style_pad_column(grid, 12, 0);
  create_stepper(grid, F_DOSE, "IN");
  create_stepper(grid, F_YIELD, "OUT");
  create_stepper(grid, F_GRIND, "GRIND");
  create_stepper(grid, F_TIME, "TIME");

  lv_obj_t *footer = ui_box(ed.screen);
  lv_obj_set_size(footer, LV_PCT(100), 56);
  ui_flex(footer, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 12);
  ed.status = ui_label(footer, &font_inter_medium_15, UI_COLOR_MUTED, "");
  lv_obj_set_flex_grow(ed.status, 1);
  lv_label_set_long_mode(ed.status, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_t *cancel = ui_card(footer, UI_COLOR_CARD, 14, 0);
  lv_obj_set_size(cancel, 140, 56);
  lv_obj_set_clickable(cancel, true);
  lv_obj_add_event_cb(cancel, ui_nav_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)UI_NAV_BACK);
  lv_obj_center(ui_label(cancel, &font_inter_semibold_14, UI_COLOR_TEXT, "Cancel"));
  ed.save = ui_card(footer, UI_COLOR_CREMA, 14, 0);
  lv_obj_set_size(ed.save, 200, 56);
  lv_obj_set_clickable(ed.save, true);
  lv_obj_add_event_cb(ed.save, save_clicked, LV_EVENT_CLICKED, NULL);
  ed.save_text = ui_label(ed.save, &font_inter_semibold_14, UI_COLOR_BG, "Save");
  lv_obj_center(ed.save_text);
}

void ui_show_editor(const ui_model_t *m) {
  const ui_recipe_t *rec = ui_current_recipe(m);
  if (!rec) return;
  ed.local = m->source == UI_BEANS_LOCAL;
  // a fresh start unless this recipe, unchanged in its source, is already being edited;
  // after a save the model brings the saved values, which start over from there
  bool same = lv_screen_active() == ed.screen && same_recipe(&ed.original, rec);
  if (!same) {
    ed.original = *rec;
    ed.edited = *rec;
    ed.state = UI_SAVE_IDLE;
    ed.saved = false;
  }
  char brand[sizeof(m->bean.brand)], line[sizeof(brand) + sizeof(m->bean.name) + 8];
  ui_format_upper(brand, sizeof(brand), m->bean.brand);
  snprintf(line, sizeof(line), "%s  \xC2\xB7  %s", brand, m->bean.name);
  lv_label_set_text(ed.bean, line);
  lv_label_set_text(ed.recipe, rec->name);
  update();
  ui_load(ed.screen);
}

void ui_editor_set_state(ui_save_state_t state) {
  // idle after saving means saved: the edits are the recipe now
  if (ed.state == UI_SAVE_BUSY && state == UI_SAVE_IDLE) {
    ed.original = ed.edited;
    ed.saved = true;
  }
  ed.state = state;
  update();
}
