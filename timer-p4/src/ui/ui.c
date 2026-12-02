#include "ui.h"

#include "ui_screens.h"
#include "ui_theme.h"

lv_obj_t *ui_box(lv_obj_t *parent) {
  lv_obj_t *obj = lv_obj_create(parent);
  lv_obj_remove_style_all(obj);
  lv_obj_set_scrollable(obj, false);
  lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  return obj;
}

lv_obj_t *ui_card(lv_obj_t *parent, uint32_t color, int32_t radius, int32_t pad) {
  lv_obj_t *obj = ui_box(parent);
  lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(obj, radius, 0);
  lv_obj_set_style_pad_all(obj, pad, 0);
  return obj;
}

lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text) {
  lv_obj_t *label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
  lv_label_set_text(label, text);
  return label;
}

lv_obj_t *ui_caption(lv_obj_t *parent, const char *text) {
  lv_obj_t *label = ui_label(parent, &font_inter_semibold_12, UI_COLOR_MUTED, text);
  lv_obj_set_style_text_letter_space(label, 2, 0);
  return label;
}

void ui_flex(lv_obj_t *obj, lv_flex_flow_t flow, lv_flex_align_t main, lv_flex_align_t cross, int32_t gap) {
  lv_obj_set_flex_flow(obj, flow);
  lv_obj_set_flex_align(obj, main, cross, cross);
  lv_obj_set_style_pad_row(obj, gap, 0);
  lv_obj_set_style_pad_column(obj, gap, 0);
}

void ui_init(void) {
  ui_ready_create();
  ui_warmup_create();
  ui_out_of_range_create();
  ui_brewing_create();
  ui_shot_done_create();
}

void ui_load(lv_obj_t *screen) {
  if (lv_screen_active() != screen) lv_screen_load(screen);
}

const ui_recipe_t *ui_current_recipe(const ui_model_t *m) {
  if (!m->has_bean || m->bean.recipe_count == 0) return NULL;
  return &m->bean.recipes[m->recipe < m->bean.recipe_count ? m->recipe : 0];
}
