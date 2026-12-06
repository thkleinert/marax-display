#include "net.h"

#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mdns.h"

#if !__has_include("secrets.h")
#error "Copy timer-p4/secrets.h.example to timer-p4/secrets.h and fill it in"
#endif
#include "secrets.h"

// The country's WiFi rules: which channels may be used. Without it the C6 only transmits
// on channels 1-11 and can't join a router on 12 or 13. Override in secrets.h if needed.
#ifndef WIFI_COUNTRY
#define WIFI_COUNTRY "EU"
#endif

static const char *TAG = "net";

#define RETRY_MS 3000

static volatile bool connected;
static TaskHandle_t connector;

bool net_connected(void) {
  return connected;
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    connected = false;
    wifi_event_sta_disconnected_t *event = data;
    ESP_LOGW(TAG, "not connected (reason %d), trying again", event->reason);
    xTaskNotifyGive(connector); // the connect task waits a little, then tries again
  } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    ip_event_got_ip_t *event = data;
    ESP_LOGI(TAG, "connected as " IPSTR ", http://%s.local", IP2STR(&event->ip_info.ip), NET_HOSTNAME);
    connected = true;
  }
}

// Logs what the network offers, so a failed connection can be told apart: not found,
// the wrong band, or a security mode the C6 doesn't agree with.
static void log_network(void) {
  uint8_t mac[6];
  if (esp_wifi_get_mac(WIFI_IF_STA, mac) == ESP_OK) ESP_LOGI(TAG, "WiFi MAC " MACSTR, MAC2STR(mac));
  wifi_scan_config_t scan = {.ssid = (uint8_t *)WIFI_SSID};
  esp_err_t err = ESP_FAIL;
  // the C6 refuses a scan while it's busy connecting, so wait for it a few times
  for (int attempt = 0; attempt < 8 && err != ESP_OK; attempt++) {
    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(1000));
    err = esp_wifi_scan_start(&scan, true);
  }
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "scan failed: %s", esp_err_to_name(err));
    return;
  }
  uint16_t count = 0;
  esp_wifi_scan_get_ap_num(&count);
  wifi_ap_record_t record;
  if (count == 0 || esp_wifi_scan_get_ap_record(&record) != ESP_OK) {
    ESP_LOGW(TAG, "\"%s\" not seen (only 2.4 GHz networks can be)", WIFI_SSID);
  } else {
    ESP_LOGI(TAG, "network: %u access points, best on channel %u, %d dBm, security %d, cipher %d, 11n %d 11ax %d",
             count, record.primary, record.rssi, record.authmode, record.pairwise_cipher, record.phy_11n,
             record.phy_11ax);
  }
  esp_wifi_clear_ap_list();
}

static void connect_task(void *arg) {
  log_network();
  for (;;) {
    esp_wifi_connect();
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY); // woken when the attempt fails or the link drops
    vTaskDelay(pdMS_TO_TICKS(RETRY_MS));
  }
}

void net_start(void) {
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  esp_netif_t *sta = esp_netif_create_default_wifi_sta();
  esp_netif_set_hostname(sta, NET_HOSTNAME);
  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
  ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));

  wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&init));
  esp_wifi_set_storage(WIFI_STORAGE_RAM); // the credentials come from secrets.h every time
  wifi_country_t country = {.cc = WIFI_COUNTRY, .schan = 1, .nchan = 13, .policy = WIFI_COUNTRY_POLICY_MANUAL};
  esp_err_t err = esp_wifi_set_country(&country);
  if (err != ESP_OK) ESP_LOGW(TAG, "country %s not set: %s", WIFI_COUNTRY, esp_err_to_name(err));
  wifi_config_t config = {0};
  strncpy((char *)config.sta.ssid, WIFI_SSID, sizeof(config.sta.ssid));
  strncpy((char *)config.sta.password, WIFI_PASSWORD, sizeof(config.sta.password));
  config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
  config.sta.pmf_cfg.capable = true; // offered, not required: works with WPA2 and WPA3 routers
  config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &config));
  ESP_ERROR_CHECK(esp_wifi_start());
  wifi_country_t now = {0};
  if (esp_wifi_get_country(&now) == ESP_OK) {
    ESP_LOGI(TAG, "country %.2s, channels %u-%u", now.cc, now.schan, now.schan + now.nchan - 1);
  }
  xTaskCreate(connect_task, "wifi_connect", 4096, NULL, 3, &connector);

  if (mdns_init() == ESP_OK) {
    mdns_hostname_set(NET_HOSTNAME);
    mdns_instance_name_set("Mara X display");
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
  }
}
