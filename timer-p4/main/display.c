#include "display.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "ui_theme.h"

static const char *TAG = "display";

#define BUFFER_LINES 40 // of the landscape screen per render pass
#define TASK_STACK 16384
#define TASK_PRIORITY 4

static esp_lcd_panel_handle_t panel;
static esp_lcd_touch_handle_t touch;
static uint16_t *turned; // one render pass, turned for the panel
static SemaphoreHandle_t lock;

void display_lock(void) {
  xSemaphoreTakeRecursive(lock, portMAX_DELAY);
}

void display_unlock(void) {
  xSemaphoreGiveRecursive(lock);
}

static uint32_t tick_ms(void) {
  return (uint32_t)(esp_timer_get_time() / 1000);
}

// A screen point (x, y) lands on the panel at:
//   90°:  (y, UI_WIDTH - 1 - x)
//   270°: (UI_HEIGHT - 1 - y, x)
// which is what lv_draw_rotate does to a buffer.
static void flush(lv_display_t *disp, const lv_area_t *area, uint8_t *pixels) {
  int32_t w = lv_area_get_width(area), h = lv_area_get_height(area);
  int32_t x1, y1, x2, y2;
#if DISPLAY_ROTATION == 90
  lv_draw_rotate(pixels, turned, w, h, w * 2, h * 2, LV_DISPLAY_ROTATION_90, LV_COLOR_FORMAT_RGB565);
  x1 = area->y1;
  x2 = area->y2;
  y1 = UI_WIDTH - 1 - area->x2;
  y2 = UI_WIDTH - 1 - area->x1;
#else
  lv_draw_rotate(pixels, turned, w, h, w * 2, h * 2, LV_DISPLAY_ROTATION_270, LV_COLOR_FORMAT_RGB565);
  x1 = UI_HEIGHT - 1 - area->y2;
  x2 = UI_HEIGHT - 1 - area->y1;
  y1 = area->x1;
  y2 = area->x2;
#endif
  // copies into the panel's frame buffer, which it scans out continuously
  esp_lcd_panel_draw_bitmap(panel, x1, y1, x2 + 1, y2 + 1, turned);
  lv_display_flush_ready(disp);
}

static void touch_read(lv_indev_t *indev, lv_indev_data_t *data) {
  esp_lcd_touch_point_data_t point;
  uint8_t count = 0;
  if (esp_lcd_touch_read_data(touch) == ESP_OK) esp_lcd_touch_get_data(touch, &point, &count, 1);
  if (count == 0) {
    data->state = LV_INDEV_STATE_RELEASED;
    return;
  }
  // back from the panel's portrait coordinates to the screen's
#if DISPLAY_ROTATION == 90
  int32_t x = UI_WIDTH - 1 - point.y, y = point.x;
#else
  int32_t x = point.y, y = UI_HEIGHT - 1 - point.x;
#endif
  data->point.x = LV_CLAMP(0, x, UI_WIDTH - 1);
  data->point.y = LV_CLAMP(0, y, UI_HEIGHT - 1);
  data->state = LV_INDEV_STATE_PRESSED;
}

static void lvgl_task(void *arg) {
  for (;;) {
    display_lock();
    uint32_t wait = lv_timer_handler();
    display_unlock();
    if (wait < 2) wait = 2;
    if (wait > 20) wait = 20; // stays responsive to touch
    vTaskDelay(pdMS_TO_TICKS(wait));
  }
}

void display_start(const board_t *board) {
  panel = board->panel;
  touch = board->touch;
  lock = xSemaphoreCreateRecursiveMutex();

  lv_init();
  lv_tick_set_cb(tick_ms);
  lv_display_t *disp = lv_display_create(UI_WIDTH, UI_HEIGHT);
  lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
  size_t bytes = UI_WIDTH * BUFFER_LINES * 2;
  void *a = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  void *b = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  turned = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!a || !b || !turned) {
    ESP_LOGE(TAG, "no memory for the render buffers");
    abort();
  }
  lv_display_set_buffers(disp, a, b, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, flush);

  if (touch) {
    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_read);
    lv_indev_set_display(indev, disp);
  }

  xTaskCreatePinnedToCore(lvgl_task, "lvgl", TASK_STACK, NULL, TASK_PRIORITY, NULL, 1);
}
