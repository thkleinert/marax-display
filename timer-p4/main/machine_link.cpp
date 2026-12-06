#include "machine_link.h"

#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "../../timer/machine.h" // the parser the ESP8266 timer uses, tested in test/machine_test.cpp

static const char *TAG = "machine";

#define ROWS 2 // inner and outer row of JP1
static const char *const ROW_NAMES[ROWS] = {"inner row", "outer row"};
static const uart_port_t PORTS[ROWS] = {UART_NUM_1, UART_NUM_2}; // UART0 is the console
static const int FROM_MACHINE[ROWS] = {52, 33}; // column 4: machine TX
static const int TO_MACHINE[ROWS] = {51, 31};   // column 5: machine RX
static const int REED[ROWS] = {50, 30};         // column 6: reed switch

#define BAUD 9600
#define REQUEST_AFTER_US (5 * 1000000LL)  // no data for this long: send XON again, like the ESP8266
#define FLIP_AFTER_US (10 * 1000000LL)    // no valid line for this long: try the other polarity
#define FRESH_US (5 * 1000000LL)          // how long a reading counts as current
// The vibratory pump's magnet makes the reed switch flutter at 50 Hz while it runs; at
// other times it may stay closed. The serial wire next to it in the cable couples a short
// spike into it with every line the machine sends, once a second. So the pump counts as
// running while the switch has stayed closed for REED_SOLID_US, or closed REED_FLUTTER_EDGES
// times within REED_FLUTTER_US (an interrupt catches every closing edge), and for
// REED_HOLD_US after either. The timer logic adds its own 500 ms before the pump stops.
#define REED_SOLID_US (30 * 1000LL)
#define REED_FLUTTER_EDGES 3
#define REED_FLUTTER_US (100 * 1000LL)
#define REED_HOLD_US (100 * 1000LL)

struct Row {
  unsigned long bytes, valid, invalid;
  char last_line[40];
  bool reed_closed;
  unsigned long reed_closures;
  int64_t reed_changed_at; // when the stable state last changed
  int64_t last_run_ms;     // how long the switch was last closed
};

static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static Row rows[ROWS];
static MachineData latest;
static int64_t latest_at = -1; // when `latest` arrived, -1 never
static int latest_row = -1;
static uint32_t readings; // valid lines so far
static bool inverted;           // the V2 sends inverted, the V1 (with the ESP8266 timer) doesn't
static unsigned long flips;
static volatile unsigned long edges[ROWS]; // level changes on the machine TX pins, for the status page

// per row, under `lock`: the last closing edges (esp_timer µs, a ring), and the last time
// the switch counted as closed
static int64_t reed_closings[ROWS][REED_FLUTTER_EDGES];
static unsigned reed_closings_next[ROWS];
static int64_t reed_closed_at[ROWS] = {-1, -1};
static volatile unsigned long reed_edges[ROWS];

static void IRAM_ATTR reed_edge(void *arg) {
  int r = (int)(intptr_t)arg;
  portENTER_CRITICAL_ISR(&lock);
  reed_edges[r] = reed_edges[r] + 1;
  if (gpio_get_level((gpio_num_t)REED[r]) == 0) {
    reed_closings[r][reed_closings_next[r]] = esp_timer_get_time();
    reed_closings_next[r] = (reed_closings_next[r] + 1) % REED_FLUTTER_EDGES;
  }
  portEXIT_CRITICAL_ISR(&lock);
}

static void IRAM_ATTR count_edge(void *arg) {
  int r = (int)(intptr_t)arg;
  edges[r] = edges[r] + 1;
}

static void set_polarity(bool invert) {
  for (int r = 0; r < ROWS; r++) {
    uart_set_line_inverse(PORTS[r], invert ? (UART_SIGNAL_RXD_INV | UART_SIGNAL_TXD_INV) : 0);
  }
}

static void request_output(void) {
  const char xon = 0x11; // asks the machine to (re)start sending its status
  for (int r = 0; r < ROWS; r++) uart_write_bytes(PORTS[r], &xon, 1);
}

static void got_line(int r, const char *line) {
  MachineData data;
  bool ok = parseMachineLine(line, data);
  int64_t now = esp_timer_get_time();
  portENTER_CRITICAL(&lock);
  size_t n = strnlen(line, sizeof(rows[r].last_line) - 1);
  memcpy(rows[r].last_line, line, n);
  rows[r].last_line[n] = '\0';
  if (ok) {
    rows[r].valid++;
    latest = data;
    latest_at = now;
    latest_row = r;
    readings++;
  } else {
    rows[r].invalid++;
  }
  portEXIT_CRITICAL(&lock);
}

static void poll_reed(int64_t now) {
  for (int r = 0; r < ROWS; r++) {
    bool level_closed = gpio_get_level((gpio_num_t)REED[r]) == 0;
    portENTER_CRITICAL(&lock);
    // the ring's oldest entry is the REED_FLUTTER_EDGES-th last closing edge, the newest the last
    int64_t oldest = reed_closings[r][reed_closings_next[r]];
    int64_t newest = reed_closings[r][(reed_closings_next[r] + REED_FLUTTER_EDGES - 1) % REED_FLUTTER_EDGES];
    bool solid = level_closed && newest > 0 && now - newest >= REED_SOLID_US;
    bool flutter = oldest > 0 && now - oldest < REED_FLUTTER_US;
    if (solid || flutter) reed_closed_at[r] = now;
    bool closed = reed_closed_at[r] >= 0 && now - reed_closed_at[r] < REED_HOLD_US;
    Row &row = rows[r];
    if (row.reed_closed != closed) {
      if (closed) {
        row.reed_closures++;
      } else {
        row.last_run_ms = (now - row.reed_changed_at) / 1000;
      }
      row.reed_closed = closed;
      row.reed_changed_at = now;
    }
    portEXIT_CRITICAL(&lock);
  }
}

static void machine_task(void *arg) {
  char line[ROWS][40];
  size_t length[ROWS] = {};
  int64_t last_byte = 0, window_start = esp_timer_get_time();
  unsigned long valid_at_window_start = 0;
  request_output();

  for (;;) {
    int64_t now = esp_timer_get_time();
    for (int r = 0; r < ROWS; r++) {
      uint8_t buf[64];
      int n = uart_read_bytes(PORTS[r], buf, sizeof(buf), pdMS_TO_TICKS(10));
      if (n <= 0) continue;
      last_byte = now;
      portENTER_CRITICAL(&lock);
      rows[r].bytes += n;
      portEXIT_CRITICAL(&lock);
      for (int i = 0; i < n; i++) {
        char c = (char)buf[i];
        if (c == '\n') {
          line[r][length[r]] = '\0';
          if (length[r] > 0 && line[r][length[r] - 1] == '\r') line[r][length[r] - 1] = '\0';
          if (length[r] > 0) got_line(r, line[r]);
          length[r] = 0;
        } else if (length[r] < sizeof(line[r]) - 1 && c >= ' ' && c < 0x7f) {
          line[r][length[r]++] = c;
        } else if (c < ' ' && c != '\r') {
          length[r] = 0; // garbage, likely the wrong polarity: start the line over
        }
      }
    }
    poll_reed(now);

    if (now - last_byte > REQUEST_AFTER_US) {
      request_output();
      last_byte = now;
    }
    if (now - window_start > FLIP_AFTER_US) {
      unsigned long valid = rows[0].valid + rows[1].valid;
      if (valid == valid_at_window_start) { // nothing readable: maybe the other polarity
        inverted = !inverted;
        flips++;
        set_polarity(inverted);
        request_output();
      }
      valid_at_window_start = valid;
      window_start = now;
    }
  }
}

void machine_start(void) {
  for (int r = 0; r < ROWS; r++) {
    uart_config_t config = {};
    config.baud_rate = BAUD;
    config.data_bits = UART_DATA_8_BITS;
    config.parity = UART_PARITY_DISABLE;
    config.stop_bits = UART_STOP_BITS_1;
    config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    config.source_clk = UART_SCLK_DEFAULT;
    ESP_ERROR_CHECK(uart_driver_install(PORTS[r], 1024, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(PORTS[r], &config));
    ESP_ERROR_CHECK(uart_set_pin(PORTS[r], TO_MACHINE[r], FROM_MACHINE[r], UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    gpio_pullup_en((gpio_num_t)FROM_MACHINE[r]); // an empty pin reads as an idle line, not noise

    gpio_config_t reed = {};
    reed.pin_bit_mask = 1ULL << REED[r];
    reed.mode = GPIO_MODE_INPUT;
    reed.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&reed);
  }
  set_polarity(inverted);
  gpio_install_isr_service(0); // may already run for the touch panel
  for (int r = 0; r < ROWS; r++) {
    gpio_set_intr_type((gpio_num_t)FROM_MACHINE[r], GPIO_INTR_ANYEDGE);
    gpio_isr_handler_add((gpio_num_t)FROM_MACHINE[r], count_edge, (void *)(intptr_t)r);
    gpio_set_intr_type((gpio_num_t)REED[r], GPIO_INTR_ANYEDGE);
    gpio_isr_handler_add((gpio_num_t)REED[r], reed_edge, (void *)(intptr_t)r);
    gpio_intr_enable((gpio_num_t)REED[r]);
    gpio_intr_enable((gpio_num_t)FROM_MACHINE[r]);
  }
  xTaskCreate(machine_task, "machine", 4096, NULL, 5, NULL);
  ESP_LOGI(TAG, "listening on JP1 columns 4-6, both rows");
}

bool machine_latest(int *hx_temp, int *steam_temp, bool *heating) {
  portENTER_CRITICAL(&lock);
  bool fresh = latest_at >= 0 && esp_timer_get_time() - latest_at < FRESH_US;
  if (fresh) {
    *hx_temp = latest.hxTemp;
    *steam_temp = latest.steamTemp;
    *heating = latest.heating;
  }
  portEXIT_CRITICAL(&lock);
  return fresh;
}

void machine_reading(MachineData &data, uint32_t &count, int64_t &at_us) {
  portENTER_CRITICAL(&lock);
  data = latest;
  count = readings;
  at_us = latest_at;
  portEXIT_CRITICAL(&lock);
}

bool machine_pump_running(void) {
  portENTER_CRITICAL(&lock);
  bool running = rows[0].reed_closed || rows[1].reed_closed;
  portEXIT_CRITICAL(&lock);
  return running;
}

void machine_describe(char *text, size_t size) {
  portENTER_CRITICAL(&lock);
  Row copy[ROWS];
  memcpy(copy, rows, sizeof(copy));
  MachineData data = latest;
  int64_t age_ms = latest_at < 0 ? -1 : (esp_timer_get_time() - latest_at) / 1000;
  int from_row = latest_row;
  bool inv = inverted;
  unsigned long flipped = flips;
  portEXIT_CRITICAL(&lock);

  size_t used = 0;
#define ADD(...) used += snprintf(text + used, used < size ? size - used : 0, __VA_ARGS__)
  ADD("\nMachine serial (JP1 column 4, %s polarity, switched %lu times)\n", inv ? "inverted" : "normal", flipped);
  if (age_ms < 0) {
    ADD("  no valid line yet\n");
  } else {
    ADD("  latest from the %s, %lld s ago: hx %d C, steam %d C (target %d), heating %s, mode %c\n",
        ROW_NAMES[from_row], age_ms / 1000, data.hxTemp, data.steamTemp, data.targetSteamTemp,
        data.heating ? "on" : "off", data.mode);
  }
  for (int r = 0; r < ROWS; r++) {
    ADD("  %s (GPIO%d): %lu bytes, %lu valid lines, %lu damaged, last \"%s\"; pin %s now, %lu level changes\n",
        ROW_NAMES[r], FROM_MACHINE[r], copy[r].bytes, copy[r].valid, copy[r].invalid, copy[r].last_line,
        gpio_get_level((gpio_num_t)FROM_MACHINE[r]) ? "high" : "low", edges[r]);
  }
  ADD("\nReed switch (JP1 column 6)\n");
  for (int r = 0; r < ROWS; r++) {
    ADD("  %s (GPIO%d): %s, closed %lu times, last run %.1f s, %lu edges\n", ROW_NAMES[r], REED[r],
        copy[r].reed_closed ? "CLOSED" : "open", copy[r].reed_closures, copy[r].last_run_ms / 1000.0, reed_edges[r]);
  }
#undef ADD
}
