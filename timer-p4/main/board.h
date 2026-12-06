// The Guition JC4880P443C's screen, touch and backlight. Pins and panel settings are in
// board.c; the board's sources are listed in README.md.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch.h"

// the panel is portrait; the screens are landscape and turned in display.c
#define BOARD_LCD_WIDTH 480
#define BOARD_LCD_HEIGHT 800

typedef struct {
  esp_lcd_panel_handle_t panel;
  esp_lcd_touch_handle_t touch;
} board_t;

/** Powers up the panel and touch; the backlight stays off until board_backlight(). */
esp_err_t board_init(board_t *board);

/** Backlight brightness, 0 (off) to 100. */
void board_backlight(uint8_t percent);

/** How often the BOOT button (the right one of the pair) was pressed since the start. */
uint32_t board_button_presses(void);

/** The board's only I2C bus (touch, audio codec, camera), or NULL before board_init(). */
i2c_master_bus_handle_t board_i2c(void);

/** The BOOT button and what answers on the I2C bus (the camera's id among it), for /diag. */
void board_describe(char *text, size_t size);
