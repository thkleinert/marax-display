// Colours, spacing and small builders shared by all screens.
#pragma once

#include "lvgl.h"
#include "fonts/fonts.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UI_WIDTH 800
#define UI_HEIGHT 480

// warm dark ground and surfaces
#define UI_COLOR_BG 0x0F0E0D
#define UI_COLOR_CARD 0x1C1A18
#define UI_COLOR_TILE 0x252220
#define UI_COLOR_LINE 0x2E2A27
#define UI_COLOR_RAISED 0x3A3531
#define UI_COLOR_TEXT 0xF4F0EA
#define UI_COLOR_MUTED 0xA39B91

// machine states: blue and orange differ in lightness too, not just in hue
#define UI_COLOR_READY 0x22C55E
#define UI_COLOR_HEAT 0xFBBF24
#define UI_COLOR_COOL 0x60A5FA
#define UI_COLOR_ALERT 0xF87171 // something to do at the machine: the water tank
#define UI_COLOR_HOT 0xFB923C // above the brew range: orange, apart from HEAT's amber (heating, waiting)
#define UI_COLOR_CREMA 0xE0A458

#define UI_OPA_TINT 36 // pill and chip backgrounds, ~14 % of the state colour
#define UI_OPA_DIM 102 // brew window on the scale, 40 %

// Lucide icons in font_icons_20, UTF-8
#define UI_ICON_FLAME "\xEE\x83\x92"         // U+E0D2
#define UI_ICON_WIFI "\xEE\x86\xAE"          // U+E1AE
#define UI_ICON_WIFI_OFF "\xEE\x86\xAF"      // U+E1AF
#define UI_ICON_CHEVRON_RIGHT "\xEE\x81\xAF" // U+E06F
#define UI_ICON_CHEVRON_LEFT "\xEE\x81\xAE"  // U+E06E
#define UI_ICON_CHECK "\xEE\x81\xAC"         // U+E06C
#define UI_ICON_ARROW_DOWN "\xEE\x81\x82"    // U+E042
#define UI_ICON_ARROW_UP "\xEE\x81\x8A"      // U+E04A
#define UI_ICON_COFFEE "\xEE\x82\x96"        // U+E096
#define UI_ICON_REFRESH "\xEE\x85\x85"       // U+E145
#define UI_ICON_CLOUD_CHECK "\xEE\x99\xAE"   // U+E66E
#define UI_ICON_MINUS "\xEE\x84\x9C"         // U+E11C
#define UI_ICON_PLUS "\xEE\x84\xBD"          // U+E13D
#define UI_ICON_BEAN "\xEE\x8E\x8F"          // U+E38F
#define UI_ICON_CAMERA "\xEE\x81\xA4"        // U+E064, also in font_icons_32
#define UI_ICON_ROTATE_CCW "\xEE\x85\x88"    // U+E148
#define UI_ICON_ALERT "\xEE\x81\xB7"         // U+E077, also in font_icons_32
#define UI_ICON_X "\xEE\x86\xB2"             // U+E1B2
#define UI_ICON_CAMERA_OFF "\xEE\x81\xA5"    // U+E065, font_icons_32 only
#define UI_ICON_WAVES "\xEE\x8A\x83"         // U+E283

/** A plain container: no border, scrolling, padding or taps of its own unless set. */
lv_obj_t *ui_box(lv_obj_t *parent);

/** A rounded surface in the given colour. */
lv_obj_t *ui_card(lv_obj_t *parent, uint32_t color, int32_t radius, int32_t pad);

/** A label with font and colour. */
lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text);

/** An upper-case caption like COFFEE or LAST SHOT. */
lv_obj_t *ui_caption(lv_obj_t *parent, const char *text);

/** Flex layout in one call: flow, main axis placement, cross axis placement, gap. */
void ui_flex(lv_obj_t *obj, lv_flex_flow_t flow, lv_flex_align_t main, lv_flex_align_t cross, int32_t gap);

#ifdef __cplusplus
}
#endif
