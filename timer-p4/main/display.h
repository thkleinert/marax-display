// LVGL on the board: the 800×480 landscape screens turned onto the 480×800 panel, touch
// turned the same way, and a task that runs LVGL.
#pragma once

#include "board.h"

/**
 * Which way the screens are turned onto the panel: 90 or 270 degrees. Flip it if the
 * picture is upside down for the way the display is mounted.
 */
#ifndef DISPLAY_ROTATION
#define DISPLAY_ROTATION 270
#endif

/** Sets up LVGL on the board and starts its task. */
void display_start(const board_t *board);

/** LVGL isn't thread-safe: hold this around any lv_ or ui_ call outside LVGL's own task. */
void display_lock(void);
void display_unlock(void);
