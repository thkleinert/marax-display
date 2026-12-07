// What the screens show and what a tap does: the bags and recipes from the bean source
// (bean_source.h), the bean picked (kept across restarts) and the clock; which screen
// shows follows the machine's state from timer_logic.cpp.
#pragma once

#include <stdbool.h>

/** Shows the first screen and hooks up the taps. Call with the display locked. */
void app_start(void);

/** Starts the clock (SNTP) and the bean source. Call once the network stack is up. */
void app_start_network(void);

/**
 * Picks a bean as a tap on the picker does, from the web page; recipe -1 for its first.
 * False if the list has no such bean or the bean no such recipe.
 */
bool app_pick(int bean_id, int recipe_id);

/** The bean and recipe picked now, -1 for none. */
void app_get_pick(int *bean_id, int *recipe_id);
