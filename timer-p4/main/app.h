// What the screens show and what a tap does: the bags and recipes from the bean source
// (bean_source.h), the bean picked (kept across restarts) and the clock; which screen
// shows follows the machine's state from timer_logic.cpp.
#pragma once

#include <stdbool.h>

#include "posix_tz.h"

/** Shows the first screen and hooks up the taps. Call with the display locked. */
void app_start(void);

/** Starts SNTP for the clock and the bean source. Call once the network stack is up. */
void app_start_network(void);

/**
 * Picks a bean as a tap on the picker does, from the web page; recipe -1 for its first.
 * False if the list has no such bean or the bean no such recipe.
 */
bool app_pick(int bean_id, int recipe_id);

/** The bean and recipe picked now, -1 for none. */
void app_get_pick(int *bean_id, int *recipe_id);

/** The display's settings for the web page. */
typedef struct {
  int widget;         // ui_widget_id_t shown on Ready
  int widget_setting; // as set, -1 for the default (the bean card)
  char tz[POSIX_TZ_MAX + 1]; // the time zone, POSIX TZ
  int hour, minute; // local time, hour -1 while unknown
  int year, month, day;
} app_settings_t;

void app_get_settings(app_settings_t *out);

/** The widget on Ready, a ui_widget_id_t or -1 for the default. False if it isn't stored; it's used even then. */
bool app_set_widget(int widget);

/**
 * The time zone for the clock, a POSIX TZ string, "" for the default. False if it isn't
 * one (see posix_tz.h) or isn't stored; a valid one is used even then.
 */
bool app_set_timezone(const char *tz);

/** TIMEZONE from secrets.h, or Central European time. */
const char *app_default_timezone(void);
