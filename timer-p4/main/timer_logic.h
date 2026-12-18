// The timer's logic, ported from the ESP8266/OLED timer (git tag esp8266-oled): machine status, warm-up,
// pump and shot detection, the shot counter, screensaver and display off, the brew range,
// and the history for the web page. Everything runs in LVGL's task (app.c calls
// timer_update every 100 ms); the web server's calls take the display lock.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ui.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Which screen the machine's state asks for. */
typedef enum {
  TIMER_READY,
  TIMER_WARMUP,
  TIMER_OUT_OF_RANGE,
  TIMER_PREPARING, // after the flush FLUSH FIRST asked for, until coffee and steam are ready: out of range's screen
  TIMER_NO_WATER,  // the machine stopped heating, the tank looks empty: out of range's screen
  TIMER_BREWING,
  TIMER_SHOT_DONE,
  TIMER_SCREENSAVER,
  TIMER_OFF, // no machine data for a while: backlight off
} timer_screen_t;

/** Loads the stored counter and settings and resumes a warm-up after a restart. */
void timer_start(void);

/**
 * Reads the machine and the pump and fills the model's machine fields. inactive_ms: time
 * since the last tap on the screen, which counts as activity for the screensaver.
 */
timer_screen_t timer_update(ui_model_t *model, uint32_t inactive_ms);

/** The shot screen was left by a tap (grind suggestion, adjust recipe). */
void timer_dismiss_shot(void);

/** JSON for the web page, the same as the ESP8266 timer's /api/status and /api/history. */
void timer_status_json(char *json, size_t size);
void timer_history_json(char *json, size_t size);

/** Settings from the web page; false for values out of range. */
bool timer_set_shot_count(uint32_t count);
bool timer_set_brew_range(int low, int high);
/** °C the steam boiler needs before READY (a flush before the first shot heats it), 0 for off. */
bool timer_set_steam_min(int temp);

#define TIMER_BREW_TEMP_LIMIT_MIN 80
#define TIMER_BREW_TEMP_LIMIT_MAX 105
#define TIMER_STEAM_MIN_LIMIT_MIN 100 // the steam minimum, when not 0
#define TIMER_STEAM_MIN_LIMIT_MAX 150

#ifdef __cplusplus
}
#endif
