#include <stdio.h>
#include "board.h"

#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "driver/ledc.h"
#include "esp_check.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_st7701.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_ldo_regulator.h"

static const char *TAG = "board";

#define PIN_LCD_RESET 5
#define PIN_BACKLIGHT 23 // enables the backlight's boost converter, PWM dims it
#define PIN_I2C_SDA 7
#define PIN_I2C_SCL 8

#define DSI_PHY_LDO_CHANNEL 3 // powers the MIPI-DSI PHY
#define DSI_PHY_LDO_MV 2500
#define DSI_LANES 2
#define DSI_LANE_MBPS 500
// 30 MHz divides the 240 MHz source exactly; about 53 frames a second with this timing
#define DPI_CLOCK_MHZ 30

// The panel maker's init sequence for this board, as ESPHome's JC4880P443 model has it.
// The ST7701 driver's own default table leaves this panel black.
#define CMD(c, ...) {c, (uint8_t[]){__VA_ARGS__}, sizeof((uint8_t[]){__VA_ARGS__}), 0}
static const st7701_lcd_init_cmd_t panel_init[] = {
    CMD(0xFF, 0x77, 0x01, 0x00, 0x00, 0x13),
    CMD(0xEF, 0x08),
    CMD(0xFF, 0x77, 0x01, 0x00, 0x00, 0x10),
    CMD(0xC0, 0x63, 0x00),
    CMD(0xC1, 0x0D, 0x02),
    CMD(0xC2, 0x10, 0x08),
    CMD(0xCC, 0x10),
    CMD(0xB0, 0x80, 0x09, 0x53, 0x0C, 0xD0, 0x07, 0x0C, 0x09, 0x09, 0x28, 0x06, 0xD4, 0x13, 0x69, 0x2B, 0x71),
    CMD(0xB1, 0x80, 0x94, 0x5A, 0x10, 0xD3, 0x06, 0x0A, 0x08, 0x08, 0x25, 0x03, 0xD3, 0x12, 0x66, 0x6A, 0x0D),
    CMD(0xFF, 0x77, 0x01, 0x00, 0x00, 0x11),
    CMD(0xB0, 0x5D),
    CMD(0xB1, 0x58),
    CMD(0xB2, 0x87),
    CMD(0xB3, 0x80),
    CMD(0xB5, 0x4E),
    CMD(0xB7, 0x85),
    CMD(0xB8, 0x21),
    CMD(0xB9, 0x10, 0x1F),
    CMD(0xBB, 0x03),
    CMD(0xBC, 0x00),
    CMD(0xC1, 0x78),
    CMD(0xC2, 0x78),
    CMD(0xD0, 0x88),
    CMD(0xE0, 0x00, 0x3A, 0x02),
    CMD(0xE1, 0x04, 0xA0, 0x00, 0xA0, 0x05, 0xA0, 0x00, 0xA0, 0x00, 0x40, 0x40),
    CMD(0xE2, 0x30, 0x00, 0x40, 0x40, 0x32, 0xA0, 0x00, 0xA0, 0x00, 0xA0, 0x00, 0xA0, 0x00),
    CMD(0xE3, 0x00, 0x00, 0x33, 0x33),
    CMD(0xE4, 0x44, 0x44),
    CMD(0xE5, 0x09, 0x2E, 0xA0, 0xA0, 0x0B, 0x30, 0xA0, 0xA0, 0x05, 0x2A, 0xA0, 0xA0, 0x07, 0x2C, 0xA0, 0xA0),
    CMD(0xE6, 0x00, 0x00, 0x33, 0x33),
    CMD(0xE7, 0x44, 0x44),
    CMD(0xE8, 0x08, 0x2D, 0xA0, 0xA0, 0x0A, 0x2F, 0xA0, 0xA0, 0x04, 0x29, 0xA0, 0xA0, 0x06, 0x2B, 0xA0, 0xA0),
    CMD(0xEB, 0x00, 0x00, 0x4E, 0x4E, 0x00, 0x00, 0x00),
    CMD(0xEC, 0x08, 0x01),
    CMD(0xED, 0xB0, 0x2B, 0x98, 0xA4, 0x56, 0x7F, 0xFF, 0xFF, 0xFF, 0xFF, 0xF7, 0x65, 0x4A, 0x89, 0xB2, 0x0B),
    CMD(0xEF, 0x08, 0x08, 0x08, 0x45, 0x3F, 0x54),
    CMD(0xFF, 0x77, 0x01, 0x00, 0x00, 0x00),
    {0x11, NULL, 0, 120}, // sleep out
    {0x29, NULL, 0, 20},  // display on
};

static esp_err_t init_backlight(void) {
  ledc_timer_config_t timer = {
      .speed_mode = LEDC_LOW_SPEED_MODE,
      .duty_resolution = LEDC_TIMER_10_BIT,
      .timer_num = LEDC_TIMER_0,
      .freq_hz = 5000,
      .clk_cfg = LEDC_AUTO_CLK,
  };
  ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "backlight timer");
  ledc_channel_config_t channel = {
      .gpio_num = PIN_BACKLIGHT,
      .speed_mode = LEDC_LOW_SPEED_MODE,
      .channel = LEDC_CHANNEL_0,
      .timer_sel = LEDC_TIMER_0,
      .duty = 0,
  };
  return ledc_channel_config(&channel);
}

void board_backlight(uint8_t percent) {
  if (percent > 100) percent = 100;
  ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 1023u * percent / 100);
  ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

static esp_err_t init_panel(esp_lcd_panel_handle_t *panel) {
  static esp_ldo_channel_handle_t phy_power;
  esp_ldo_channel_config_t ldo = {.chan_id = DSI_PHY_LDO_CHANNEL, .voltage_mv = DSI_PHY_LDO_MV};
  ESP_RETURN_ON_ERROR(esp_ldo_acquire_channel(&ldo, &phy_power), TAG, "DSI PHY power");

  esp_lcd_dsi_bus_handle_t bus;
  esp_lcd_dsi_bus_config_t bus_config = {
      .bus_id = 0,
      .num_data_lanes = DSI_LANES,
      .lane_bit_rate_mbps = DSI_LANE_MBPS,
  };
  ESP_RETURN_ON_ERROR(esp_lcd_new_dsi_bus(&bus_config, &bus), TAG, "DSI bus");

  esp_lcd_panel_io_handle_t io;
  esp_lcd_dbi_io_config_t io_config = {.virtual_channel = 0, .lcd_cmd_bits = 8, .lcd_param_bits = 8};
  ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_dbi(bus, &io_config, &io), TAG, "DSI command channel");

  esp_lcd_dpi_panel_config_t dpi = {
      .virtual_channel = 0,
      .dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT,
      .dpi_clock_freq_mhz = DPI_CLOCK_MHZ,
      .in_color_format = LCD_COLOR_FMT_RGB565,
      .num_fbs = 1,
      .video_timing = {
          .h_size = BOARD_LCD_WIDTH,
          .v_size = BOARD_LCD_HEIGHT,
          .hsync_pulse_width = 12,
          .hsync_back_porch = 42,
          .hsync_front_porch = 42,
          .vsync_pulse_width = 2,
          .vsync_back_porch = 8,
          .vsync_front_porch = 166,
      },
  };
  st7701_vendor_config_t vendor = {
      .init_cmds = panel_init,
      .init_cmds_size = sizeof(panel_init) / sizeof(panel_init[0]),
      .mipi_config = {.dsi_bus = bus, .dpi_config = &dpi},
      .flags = {.use_mipi_interface = 1},
  };
  esp_lcd_panel_dev_config_t dev = {
      .reset_gpio_num = PIN_LCD_RESET,
      .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
      .bits_per_pixel = 16,
      .vendor_config = &vendor,
  };
  ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7701(io, &dev, panel), TAG, "ST7701 panel");
  ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(*panel), TAG, "panel reset");
  ESP_RETURN_ON_ERROR(esp_lcd_panel_init(*panel), TAG, "panel init");
  return esp_lcd_panel_disp_on_off(*panel, true);
}

static i2c_master_bus_handle_t i2c; // the board's only I2C bus: touch, audio codec, camera

i2c_master_bus_handle_t board_i2c(void) {
  return i2c;
}

static esp_err_t init_touch(esp_lcd_touch_handle_t *touch) {
  i2c_master_bus_config_t i2c_config = {
      .i2c_port = 0,
      .sda_io_num = PIN_I2C_SDA,
      .scl_io_num = PIN_I2C_SCL,
      .clk_source = I2C_CLK_SRC_DEFAULT,
      .glitch_ignore_cnt = 7,
      .flags.enable_internal_pullup = true,
  };
  ESP_RETURN_ON_ERROR(i2c_new_master_bus(&i2c_config, &i2c), TAG, "I2C bus");

  esp_lcd_panel_io_handle_t io;
  esp_lcd_panel_io_i2c_config_t io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
  io_config.scl_speed_hz = 400000;
  ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(i2c, &io_config, &io), TAG, "touch I2C");

  // reset and interrupt left to the board, like the maker's demo: the driver needs extra
  // configuration to drive them and fails to read the chip without it
  esp_lcd_touch_config_t config = {
      .x_max = BOARD_LCD_WIDTH,
      .y_max = BOARD_LCD_HEIGHT,
      .rst_gpio_num = GPIO_NUM_NC,
      .int_gpio_num = GPIO_NUM_NC,
  };
  return esp_lcd_touch_new_i2c_gt911(io, &config, touch);
}

// SW1 (BOOT, GPIO35): only a strap while powering on, an ordinary button after that.
// SW2 is the chip's reset and SW3 the battery charger's power key, neither reaches a GPIO.
#define PIN_BOOT_BUTTON 35
static volatile uint32_t boot_presses;
static volatile bool boot_down;

static void poll_button(void *arg) {
  bool down = gpio_get_level(PIN_BOOT_BUTTON) == 0;
  if (down && !boot_down) boot_presses = boot_presses + 1;
  boot_down = down;
}

uint32_t board_button_presses(void) {
  return boot_presses;
}

static void init_button(void) {
  gpio_config_t config = {
      .pin_bit_mask = 1ULL << PIN_BOOT_BUTTON,
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_ENABLE,
  };
  gpio_config(&config);
  const esp_timer_create_args_t args = {.callback = poll_button, .name = "button"};
  esp_timer_handle_t timer;
  if (esp_timer_create(&args, &timer) == ESP_OK) esp_timer_start_periodic(timer, 20 * 1000);
}

void board_describe(char *text, size_t size) {
  size_t used = 0;
#define ADD(...) used += snprintf(text + used, used < size ? size - used : 0, __VA_ARGS__)
  ADD("\nBOOT button (GPIO35): %s, pressed %lu times\n", boot_down ? "DOWN" : "up", (unsigned long)boot_presses);
  if (!i2c) {
    ADD("I2C bus: not running\n");
    return;
  }
  ADD("I2C bus (GPIO7/8), answering:");
  bool camera = false;
  for (uint16_t a = 0x08; a < 0x78; a++) {
    if (i2c_master_probe(i2c, a, 20) == ESP_OK) {
      ADD(" 0x%02X", a);
      camera |= a == 0x36;
    }
  }
  ADD("  (0x18 audio codec, 0x5D/0x14 touch, 0x36 camera)\n");
  if (!camera) {
    ADD("camera: nothing at 0x36\n");
    return;
  }
  // the OV02C10's chip id is 0x5602 in registers 0x300A-0x300B (16-bit register addresses)
  i2c_device_config_t dev = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = 0x36, .scl_speed_hz = 100000};
  i2c_master_dev_handle_t cam;
  if (i2c_master_bus_add_device(i2c, &dev, &cam) != ESP_OK) {
    ADD("camera: answers at 0x36, couldn't add it\n");
    return;
  }
  uint8_t reg[2] = {0x30, 0x0A}, id[3] = {0};
  esp_err_t err = i2c_master_transmit_receive(cam, reg, 2, id, 3, 50);
  i2c_master_bus_rm_device(cam);
  if (err != ESP_OK) {
    ADD("camera: answers at 0x36, reading its id failed: %s\n", esp_err_to_name(err));
  } else {
    ADD("camera: id 0x%02X%02X (0x300A-0x300B), next 0x%02X%s\n", id[0], id[1], id[2],
        id[0] == 0x56 && id[1] == 0x02 ? " = OV02C10" : "");
  }
#undef ADD
}

esp_err_t board_init(board_t *board) {
  init_button();
  ESP_RETURN_ON_ERROR(init_backlight(), TAG, "backlight");
  ESP_RETURN_ON_ERROR(init_panel(&board->panel), TAG, "panel");
  esp_err_t err = init_touch(&board->touch);
  if (err != ESP_OK) {
    // the screen is still useful without touch, so carry on
    ESP_LOGE(TAG, "touch not found (%s)", esp_err_to_name(err));
    board->touch = NULL;
  }
  return ESP_OK;
}
