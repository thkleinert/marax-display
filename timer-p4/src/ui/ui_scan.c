// Scanning a new bag: the camera's live picture in a portrait frame on the left, what to
// do and the buttons on the right. After "Take photo" the photo stays in the frame while
// Open Beans reads the label, then the brand and name it read wait for "Add bag".

#include <stdio.h>
#include <string.h>

#include "ui.h"
#include "ui_format.h"
#include "ui_parts.h"
#include "ui_screens.h"
#include "ui_theme.h"

#define PAD 24
#define BUTTON_HEIGHT 56
#define CORNER 26 // the arms of the framing marks on the live picture

typedef struct {
  lv_obj_t *obj, *icon, *text;
} button_t;

static struct {
  lv_obj_t *screen;
  lv_obj_t *frame, *image, *placeholder, *placeholder_icon, *placeholder_text, *marks;
  lv_obj_t *alert, *caption, *title, *brand, *name, *body, *hint;
  lv_obj_t *waiting, *spinner, *elapsed;
  lv_obj_t *photo_line, *photo_icon, *photo_text, *message;
  button_t cancel, retake, take, add;
  ui_scan_state_t state;
} sc;

static ui_scan_cb_t scan_cb;

void ui_set_scan_cb(ui_scan_cb_t cb) {
  scan_cb = cb;
}

static void set_enabled(button_t *b, bool enabled) {
  lv_obj_set_style_opa(b->obj, enabled ? LV_OPA_COVER : LV_OPA_40, 0);
}

static void update_buttons(void) {
  ui_scan_state_t s = sc.state;
  bool camera = s == UI_SCAN_STARTING || s == UI_SCAN_PREVIEW || s == UI_SCAN_TAKING;
  bool result = s == UI_SCAN_RESULT || s == UI_SCAN_ADDING;
  ui_hide(sc.take.obj, !camera);
  ui_hide(sc.add.obj, !result);
  ui_hide(sc.retake.obj, !(result || s == UI_SCAN_ERROR));
  set_enabled(&sc.take, s == UI_SCAN_PREVIEW);
  lv_label_set_text(sc.take.text, s == UI_SCAN_TAKING ? "Taking the photo\xE2\x80\xA6" : "Take photo");
  set_enabled(&sc.add, s == UI_SCAN_RESULT);
  lv_label_set_text(sc.add.text, s == UI_SCAN_ADDING ? "Adding\xE2\x80\xA6" : "Add bag");
  set_enabled(&sc.retake, s != UI_SCAN_ADDING);
  set_enabled(&sc.cancel, s != UI_SCAN_ADDING);
  // on an error Retake is the way on, so it takes the accent
  bool primary = s == UI_SCAN_ERROR;
  lv_obj_set_style_bg_color(sc.retake.obj, lv_color_hex(primary ? UI_COLOR_CREMA : UI_COLOR_CARD), 0);
  lv_obj_set_style_text_color(sc.retake.obj, lv_color_hex(primary ? UI_COLOR_BG : UI_COLOR_TEXT), 0);
  lv_obj_set_flex_grow(sc.retake.obj, primary ? 1 : 0);
  lv_obj_set_width(sc.retake.obj, primary ? LV_SIZE_CONTENT : 150);
}

static void action_clicked(lv_event_t *e) {
  ui_scan_action_t action = (ui_scan_action_t)(uintptr_t)lv_event_get_user_data(e);
  // taps that would start something twice, or interrupt adding, do nothing
  switch (action) {
  case UI_SCAN_TAKE:
    if (sc.state != UI_SCAN_PREVIEW) return;
    sc.state = UI_SCAN_TAKING;
    update_buttons();
    break;
  case UI_SCAN_ADD:
    if (sc.state != UI_SCAN_RESULT) return;
    sc.state = UI_SCAN_ADDING;
    lv_label_set_text(sc.message, "");
    ui_hide(sc.message, true);
    update_buttons();
    break;
  default:
    if (sc.state == UI_SCAN_ADDING) return;
    break;
  }
  if (scan_cb) scan_cb(action);
}

static button_t make_button(lv_obj_t *parent, const char *icon, const char *text, bool primary, ui_scan_action_t action) {
  button_t b;
  b.obj = ui_card(parent, primary ? UI_COLOR_CREMA : UI_COLOR_CARD, 14, 0);
  lv_obj_set_height(b.obj, BUTTON_HEIGHT);
  lv_obj_set_style_pad_hor(b.obj, 20, 0);
  lv_obj_set_clickable(b.obj, true);
  lv_obj_set_style_text_color(b.obj, lv_color_hex(primary ? UI_COLOR_BG : UI_COLOR_TEXT), 0);
  lv_obj_add_event_cb(b.obj, action_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)action);
  ui_flex(b.obj, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, 10);
  // the label colours follow the button's, set on the button
  b.icon = NULL;
  if (icon) {
    b.icon = lv_label_create(b.obj);
    lv_obj_set_style_text_font(b.icon, &font_icons_20, 0);
    lv_label_set_text(b.icon, icon);
  }
  b.text = lv_label_create(b.obj);
  lv_obj_set_style_text_font(b.text, &font_inter_semibold_14, 0);
  lv_label_set_text(b.text, text);
  return b;
}

/** An L of two bars in a corner of the live picture, where the label should go. */
static void corner_mark(lv_obj_t *parent, lv_align_t align) {
  lv_obj_t *h = ui_card(parent, UI_COLOR_TEXT, 2, 0);
  lv_obj_set_size(h, CORNER, 4);
  lv_obj_set_style_opa(h, LV_OPA_70, 0);
  lv_obj_align(h, align, 0, 0);
  lv_obj_t *v = ui_card(parent, UI_COLOR_TEXT, 2, 0);
  lv_obj_set_size(v, 4, CORNER);
  lv_obj_set_style_opa(v, LV_OPA_70, 0);
  lv_obj_align(v, align, 0, 0);
}

static void create_frame(lv_obj_t *parent) {
  sc.frame = ui_card(parent, UI_COLOR_CARD, 20, 0);
  lv_obj_set_size(sc.frame, UI_SCAN_IMAGE_WIDTH, UI_SCAN_IMAGE_HEIGHT);
  lv_obj_set_style_clip_corner(sc.frame, true, 0);

  sc.placeholder = ui_box(sc.frame);
  lv_obj_set_width(sc.placeholder, LV_PCT(100));
  lv_obj_center(sc.placeholder);
  ui_flex(sc.placeholder, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, 12);
  sc.placeholder_icon = ui_label(sc.placeholder, &font_icons_32, UI_COLOR_MUTED, UI_ICON_CAMERA);
  sc.placeholder_text = ui_label(sc.placeholder, &font_inter_medium_15, UI_COLOR_MUTED, "");
  lv_obj_set_style_text_align(sc.placeholder_text, LV_TEXT_ALIGN_CENTER, 0);

  sc.image = lv_image_create(sc.frame);
  lv_obj_set_size(sc.image, UI_SCAN_IMAGE_WIDTH, UI_SCAN_IMAGE_HEIGHT);

  // framing marks inset from the corners, over the live picture
  sc.marks = ui_box(sc.frame);
  lv_obj_set_size(sc.marks, UI_SCAN_IMAGE_WIDTH - 48, UI_SCAN_IMAGE_HEIGHT - 96);
  lv_obj_center(sc.marks);
  corner_mark(sc.marks, LV_ALIGN_TOP_LEFT);
  corner_mark(sc.marks, LV_ALIGN_TOP_RIGHT);
  corner_mark(sc.marks, LV_ALIGN_BOTTOM_LEFT);
  corner_mark(sc.marks, LV_ALIGN_BOTTOM_RIGHT);
}

void ui_scan_create(void) {
  sc.screen = lv_obj_create(NULL);
  lv_obj_remove_style_all(sc.screen);
  lv_obj_set_scrollable(sc.screen, false);
  lv_obj_set_style_bg_color(sc.screen, lv_color_hex(UI_COLOR_BG), 0);
  lv_obj_set_style_bg_opa(sc.screen, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_all(sc.screen, PAD, 0);
  ui_flex(sc.screen, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, PAD + 4);

  create_frame(sc.screen);

  lv_obj_t *side = ui_box(sc.screen);
  lv_obj_set_height(side, LV_PCT(100));
  lv_obj_set_flex_grow(side, 1);
  ui_flex(side, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 0);

  // what to do, or what was found
  lv_obj_t *text = ui_box(side);
  lv_obj_set_width(text, LV_PCT(100));
  lv_obj_set_flex_grow(text, 1);
  ui_flex(text, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 0);
  lv_obj_set_style_pad_top(text, 6, 0);
  sc.alert = ui_label(text, &font_icons_32, UI_COLOR_HEAT, UI_ICON_ALERT);
  lv_obj_set_style_margin_bottom(sc.alert, 14, 0);
  sc.caption = ui_caption(text, "");
  lv_obj_set_style_margin_bottom(sc.caption, 10, 0);
  sc.title = ui_label(text, &font_sg_semibold_30, UI_COLOR_TEXT, "");
  lv_obj_set_width(sc.title, LV_PCT(100));
  lv_obj_set_style_margin_bottom(sc.title, 18, 0);
  sc.brand = ui_label(text, &font_inter_semibold_19, UI_COLOR_CREMA, "");
  lv_obj_set_width(sc.brand, LV_PCT(100));
  lv_obj_set_style_text_letter_space(sc.brand, 2, 0);
  lv_label_set_long_mode(sc.brand, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_margin_bottom(sc.brand, 6, 0);
  sc.name = ui_label(text, &font_sg_semibold_30, UI_COLOR_TEXT, "");
  lv_obj_set_width(sc.name, LV_PCT(100));
  lv_obj_set_style_max_height(sc.name, 3 * 38, 0); // three lines at most
  lv_label_set_long_mode(sc.name, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_margin_bottom(sc.name, 18, 0);
  sc.body = ui_label(text, &font_inter_semibold_19, UI_COLOR_TEXT, "");
  lv_obj_set_width(sc.body, LV_PCT(100));
  lv_obj_set_style_text_line_space(sc.body, 6, 0);
  lv_obj_set_style_margin_bottom(sc.body, 14, 0);
  sc.hint = ui_label(text, &font_inter_medium_15, UI_COLOR_MUTED, "");
  lv_obj_set_width(sc.hint, LV_PCT(100));
  lv_obj_set_style_text_line_space(sc.hint, 5, 0);

  sc.photo_line = ui_box(text);
  ui_flex(sc.photo_line, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 10);
  sc.photo_icon = ui_label(sc.photo_line, &font_icons_20, UI_COLOR_READY, UI_ICON_CHECK);
  sc.photo_text = ui_label(sc.photo_line, &font_inter_medium_15, UI_COLOR_MUTED, "");
  sc.message = ui_label(text, &font_inter_medium_15, UI_COLOR_HEAT, "");
  lv_obj_set_width(sc.message, LV_PCT(100));
  lv_obj_set_style_margin_top(sc.message, 12, 0);

  // while Open Beans reads the label: a spinner and the time so far
  sc.waiting = ui_box(text);
  ui_flex(sc.waiting, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 16);
  lv_obj_set_style_margin_top(sc.waiting, 10, 0);
  sc.spinner = lv_spinner_create(sc.waiting);
  lv_obj_set_size(sc.spinner, 44, 44);
  lv_spinner_set_anim_params(sc.spinner, 1200, 240);
  lv_obj_set_style_arc_width(sc.spinner, 5, 0);
  lv_obj_set_style_arc_width(sc.spinner, 5, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(sc.spinner, lv_color_hex(UI_COLOR_LINE), 0);
  lv_obj_set_style_arc_color(sc.spinner, lv_color_hex(UI_COLOR_CREMA), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(sc.spinner, true, LV_PART_INDICATOR);
  sc.elapsed = ui_label(sc.waiting, &font_sg_semibold_26, UI_COLOR_MUTED, "");

  lv_obj_t *buttons = ui_box(side);
  lv_obj_set_size(buttons, LV_PCT(100), BUTTON_HEIGHT);
  ui_flex(buttons, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 12);
  sc.cancel = make_button(buttons, NULL, "Cancel", false, UI_SCAN_CANCEL);
  lv_obj_set_width(sc.cancel.obj, 130);
  sc.retake = make_button(buttons, UI_ICON_ROTATE_CCW, "Retake", false, UI_SCAN_RETAKE);
  sc.take = make_button(buttons, UI_ICON_CAMERA, "Take photo", true, UI_SCAN_TAKE);
  lv_obj_set_flex_grow(sc.take.obj, 1);
  sc.add = make_button(buttons, UI_ICON_CHECK, "Add bag", true, UI_SCAN_ADD);
  lv_obj_set_flex_grow(sc.add.obj, 1);
}

void ui_scan_set_image(const lv_image_dsc_t *image) {
  if (image) {
    if (lv_image_get_src(sc.image) == image) {
      lv_obj_invalidate(sc.image); // the same buffer with a new picture in it
    } else {
      lv_image_set_src(sc.image, image);
    }
  }
  ui_hide(sc.image, image == NULL);
  ui_hide(sc.placeholder, image != NULL);
}

static void set_text(lv_obj_t *label, const char *text) {
  lv_label_set_text(label, text ? text : "");
  ui_hide(label, !text || !text[0]);
}

void ui_show_scan(const ui_scan_t *s) {
  sc.state = s->state;
  bool camera = s->state == UI_SCAN_STARTING || s->state == UI_SCAN_PREVIEW || s->state == UI_SCAN_TAKING;
  bool result = s->state == UI_SCAN_RESULT || s->state == UI_SCAN_ADDING;
  bool error = s->state == UI_SCAN_ERROR;

  ui_scan_set_image(s->image);
  lv_label_set_text(sc.placeholder_text, error ? "No photo" : "Starting the camera\xE2\x80\xA6");
  lv_label_set_text(sc.placeholder_icon, error ? UI_ICON_CAMERA_OFF : UI_ICON_CAMERA);
  ui_hide(sc.marks, !(camera && s->image));

  ui_hide(sc.alert, !error);
  set_text(sc.caption, error ? NULL : result ? "FOUND ON THE LABEL" : "SCAN A NEW BAG");
  char brand[sizeof(s->brand)];
  ui_format_upper(brand, sizeof(brand), s->brand);
  set_text(sc.brand, result ? brand : NULL);
  set_text(sc.name, result ? s->name : NULL);
  ui_hide(sc.photo_line, !result);
  ui_hide(sc.waiting, s->state != UI_SCAN_READING);

  switch (s->state) {
  case UI_SCAN_STARTING:
  case UI_SCAN_PREVIEW:
  case UI_SCAN_TAKING:
    set_text(sc.title, "Show the label");
    set_text(sc.body, "Hold the bag 15\xE2\x80\x93" "30 cm in front of the screen, label facing it.");
    set_text(sc.hint, s->state == UI_SCAN_TAKING
                          ? "Keep it still for a moment."
                          : "Open Beans reads the brand and name and looks for the roaster's photo. "
                            "Nothing is added until you say so.");
    set_text(sc.message, NULL);
    break;
  case UI_SCAN_READING: {
    set_text(sc.title, "Reading the label\xE2\x80\xA6");
    set_text(sc.body, NULL);
    set_text(sc.hint, "Open Beans reads the brand and name and looks for the roaster's photo. "
                      "This mostly takes under a minute, at most two and a half.");
    char elapsed[16];
    snprintf(elapsed, sizeof(elapsed), "%lu:%02lu", (unsigned long)(s->elapsed / 60), (unsigned long)(s->elapsed % 60));
    lv_label_set_text(sc.elapsed, elapsed);
    set_text(sc.message, NULL);
    break;
  }
  case UI_SCAN_RESULT:
  case UI_SCAN_ADDING:
    set_text(sc.title, NULL);
    set_text(sc.body, NULL);
    set_text(sc.hint, NULL);
    lv_label_set_text(sc.photo_icon, s->shop_photo ? UI_ICON_CHECK : UI_ICON_CAMERA);
    lv_obj_set_style_text_color(sc.photo_icon, lv_color_hex(s->shop_photo ? UI_COLOR_READY : UI_COLOR_MUTED), 0);
    lv_label_set_text(sc.photo_text, s->shop_photo ? "With the roaster's photo from their shop"
                                                   : "With this photo, no shop photo found");
    set_text(sc.message, s->state == UI_SCAN_RESULT ? s->message : NULL);
    break;
  case UI_SCAN_ERROR:
    set_text(sc.title, s->title);
    set_text(sc.body, s->message); // muted, see below
    set_text(sc.hint, NULL);
    set_text(sc.message, NULL);
    break;
  }
  lv_obj_set_style_text_color(sc.body, lv_color_hex(error ? UI_COLOR_MUTED : UI_COLOR_TEXT), 0);
  update_buttons();
  ui_load(sc.screen);
}
