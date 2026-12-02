// Screensaver: the Open Beans bean outlined over a slowly breathing glow, the clock and the
// last shot. The group moves a little each minute so nothing stays on the same pixels.
// Mockup artboard 8.

#include <stdio.h>

#include "ui.h"
#include "ui_format.h"
#include "ui_parts.h"
#include "ui_screens.h"
#include "ui_theme.h"

#define DRIFT 24 // px the group moves at most from the centre

static struct {
  lv_obj_t *screen, *group, *bean, *glow, *clock, *info;
} s;

LV_IMAGE_DECLARE(img_bean); // tools/make-bean.py
LV_IMAGE_DECLARE(img_bean_glow);

static void breathe(void *obj, int32_t v) {
  lv_obj_set_style_opa(obj, (lv_opa_t)v, 0);
}

static void wake_clicked(lv_event_t *e) {
  ui_nav(UI_NAV_WAKE);
}

void ui_screensaver_create(void) {
  s.screen = ui_screen_create();
  lv_obj_set_style_bg_color(s.screen, lv_color_hex(0x000000), 0);
  lv_obj_set_layout(s.screen, LV_LAYOUT_NONE);
  lv_obj_set_clickable(s.screen, true);
  lv_obj_add_event_cb(s.screen, wake_clicked, LV_EVENT_CLICKED, NULL);

  // a soft glow behind the bean, breathing over a few seconds; on the screen itself, as
  // the group's boxes would cut it off. Stored at half size, smooth enough to double.
  s.glow = lv_image_create(s.screen);
  lv_image_set_src(s.glow, &img_bean_glow);
  lv_image_set_scale(s.glow, 512);
  lv_obj_set_style_image_recolor(s.glow, lv_color_hex(UI_COLOR_CREMA), 0);
  lv_obj_set_style_image_recolor_opa(s.glow, LV_OPA_COVER, 0);

  s.group = ui_box(s.screen);
  lv_obj_set_clickable(s.group, false);
  ui_flex(s.group, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 6);

  s.bean = lv_image_create(s.group);
  lv_image_set_src(s.bean, &img_bean);
  lv_obj_set_style_image_recolor(s.bean, lv_color_hex(UI_COLOR_CREMA), 0);
  lv_obj_set_style_image_recolor_opa(s.bean, LV_OPA_COVER, 0);
  lv_obj_set_style_margin_bottom(s.bean, 12, 0);

  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, s.glow);
  lv_anim_set_exec_cb(&a, breathe);
  lv_anim_set_values(&a, LV_OPA_40, LV_OPA_COVER);
  lv_anim_set_duration(&a, 4000);
  lv_anim_set_reverse_duration(&a, 4000);
  lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
  lv_anim_start(&a);

  s.clock = ui_label(s.group, &font_sg_light_112, UI_COLOR_TEXT, "");
  lv_obj_set_style_text_opa(s.clock, LV_OPA_80, 0);
  lv_obj_set_style_text_letter_space(s.clock, -2, 0);
  s.info = ui_label(s.group, &font_inter_medium_15, UI_COLOR_MUTED, "");
}

void ui_show_screensaver(const ui_model_t *m) {
  ui_hide(s.clock, m->hour < 0);
  if (m->hour >= 0) lv_label_set_text_fmt(s.clock, "%02d:%02d", m->hour, m->minute);

  char last[16], info[64];
  if (m->last_shot > 0) {
    ui_format_duration(last, sizeof(last), m->last_shot);
    snprintf(info, sizeof(info), "Last shot %s  \xC2\xB7  %u today", last, (unsigned)m->shots_today);
  } else {
    snprintf(info, sizeof(info), "No shot yet today");
  }
  lv_label_set_text(s.info, info);

  // a different spot each minute, all within DRIFT of the centre
  int minute = m->hour >= 0 ? m->hour * 60 + m->minute : 0;
  int dx = (minute * 7) % (2 * DRIFT + 1) - DRIFT;
  int dy = (minute * 11) % (2 * DRIFT + 1) - DRIFT;
  lv_obj_align(s.group, LV_ALIGN_CENTER, dx, dy);
  lv_obj_update_layout(s.screen);
  lv_obj_align_to(s.glow, s.bean, LV_ALIGN_CENTER, 0, 0);
  ui_load(s.screen);
}
