// LVGL settings for rendering the screens on a PC. Everything not set here keeps
// LVGL's default (lv_conf_internal.h). Keep the visual settings in step with the
// firmware's lv_conf.h so the screenshots match the display.
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_XRGB8888 // the PNGs are written from this frame

#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

#define LV_USE_THEME_DEFAULT 0 // every screen styles itself
#define LV_USE_LODEPNG 1       // used to write the screenshots

#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF 1

#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1

#endif
