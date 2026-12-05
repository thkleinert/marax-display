// maraXcode on the ESP32-P4 display: screens from src/ui on the Guition JC4880P443C, WiFi
// through its ESP32-C6, updates over WiFi, the open bags and recipes from Open Beans and
// the machine's temperatures. The warm-up and shot logic is still to be ported (app.c).

#include "board.h"
#include "app.h"
#include "display.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "machine_link.h"
#include "net.h"
#include "nvs_flash.h"
#include "ota.h"
#include "ui.h"

static const char *TAG = "main";

void app_main(void) {
  ESP_LOGI(TAG, "maraXcode display %s", esp_app_get_description()->version);
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    err = nvs_flash_init();
  }
  ESP_ERROR_CHECK(err);

  board_t board;
  ESP_ERROR_CHECK(board_init(&board));
  display_start(&board);
  display_lock();
  ui_init();
  app_start();
  display_unlock();
  board_backlight(80);

  machine_start();
  net_start();
  app_start_network();
  ota_start();
}
