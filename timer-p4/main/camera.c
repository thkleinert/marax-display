#include "camera.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "driver/i2c_master.h"
#include "driver/isp.h"
#include "driver/jpeg_encode.h"
#include "esp_cache.h"
#include "esp_cam_ctlr.h"
#include "esp_cam_ctlr_csi.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_ldo_regulator.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "bean_source.h" // bean_source_can_scan
#include "display.h"     // DISPLAY_ROTATION
#include "ota.h"        // ota_password_ok
#include "ui.h"

static const char *TAG = "camera";

#define CAM_ADDR 0x36
#define CAM_WIDTH 1920
#define CAM_HEIGHT 1080
#define CAM_BYTES (CAM_WIDTH * CAM_HEIGHT * 2) // RGB565 out of the ISP
#define CAM_LANES 2
// The module runs on its own 24 MHz oscillator; with the table below the sensor sends about
// 640 Mbit/s per lane (its MIPI clock period register 0x4837 is 0x14, against 0x10 at 800).
#define CAM_LANE_MBPS 640
#define PHY_LDO_CHANNEL 3 // shared with the display's DSI PHY, at the same voltage
#define PHY_LDO_MV 2500

// HTS stays at the table's 2280; twice the table's VTS gives 15 frames a second and room
// for exposures up to 66 ms, as the sensor has no auto exposure of its own
#define CAM_VTS 2328
#define EXPOSURE_MAX (CAM_VTS - 8) // in the preview too: a bag held by hand blurs beyond
// The live picture on the scan screen runs at 5 frames a second: each frame is written to
// PSRAM whole (4 MB), so this keeps the camera at 21 MB/s next to the panel's refresh.
#define PREVIEW_VTS (CAM_VTS * 3)
#define PREVIEW_W UI_SCAN_IMAGE_WIDTH
#define PREVIEW_H UI_SCAN_IMAGE_HEIGHT
#define JPEG_QUALITY 90 // about 450 KB for a photo of the kitchen
#define GAIN_ONE 0x100   // analog gain in 0x3508-0x3509: 1x is 0x0100, 15.5x 0x0F80
#define GAIN_MAX 0xF80
#define AE_TARGET 105    // mean luma (0-255) to aim for
#define AE_ROUNDS 12

// The OV02C10's 2-lane RAW10 1920x1080 mode for a 24 MHz input clock, taken from an unreleased
// version of Espressif's esp_cam_sensor driver (ov02c10_settings.h, as published in
// github.com/verlab/presenca_carteirinha_ufmg include/camera/ov02c10_init_regs.h and
// github.com/sullb/esphome-p4-csi-camera). Bayer order GBRG with these window offsets. The
// software reset before it and stream on after it are written separately. The table is
// under the Apache License 2.0, see licenses/Apache-2.0.txt at the top of the repository;
// the rest of this file is under the MIT License like the rest of the project.
typedef struct {
  uint16_t reg;
  uint8_t val;
} reg_t;
// SPDX-SnippetBegin
// SPDX-SnippetCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
static const reg_t mode_1080p[] = {    {0x0301, 0x08}, {0x0303, 0x06}, {0x0304, 0x01}, {0x0305, 0x90}, {0x0313, 0x40}, {0x031c, 0x4f},
    {0x3016, 0x32}, {0x301b, 0xf0}, {0x3020, 0x97}, {0x3021, 0x23}, {0x3022, 0x01}, {0x3026, 0xb4},
    {0x3027, 0xf1}, {0x303b, 0x00}, {0x303c, 0x4f}, {0x303d, 0xe6}, {0x303e, 0x00}, {0x303f, 0x03},
    {0x3501, 0x02}, {0x3502, 0x00}, {0x3504, 0x0c}, {0x3507, 0x00}, {0x3508, 0x40}, {0x3509, 0x00},
    {0x350a, 0x01}, {0x350b, 0x00}, {0x350c, 0x41}, {0x3600, 0x84}, {0x3603, 0x08}, {0x3610, 0x57},
    {0x3611, 0x1b}, {0x3613, 0x78}, {0x3623, 0x00}, {0x3632, 0xa0}, {0x3642, 0xe8}, {0x364c, 0x70},
    {0x365d, 0x00}, {0x365f, 0x0f}, {0x3708, 0x30}, {0x3714, 0x24}, {0x3725, 0x02}, {0x3737, 0x08},
    {0x3739, 0x28}, {0x3749, 0x32}, {0x374a, 0x32}, {0x374b, 0x32}, {0x374c, 0x32}, {0x374d, 0x81},
    {0x374e, 0x81}, {0x374f, 0x81}, {0x3752, 0x36}, {0x3753, 0x36}, {0x3754, 0x36}, {0x3761, 0x00},
    {0x376c, 0x81}, {0x3774, 0x18}, {0x3776, 0x08}, {0x377c, 0x81}, {0x377d, 0x81}, {0x377e, 0x81},
    {0x37a0, 0x44}, {0x37a6, 0x44}, {0x37aa, 0x0d}, {0x37ae, 0x00}, {0x37cb, 0x03}, {0x37cc, 0x01},
    {0x37d8, 0x02}, {0x37d9, 0x10}, {0x37e1, 0x10}, {0x37e2, 0x18}, {0x37e3, 0x08}, {0x37e4, 0x08},
    {0x37e5, 0x02}, {0x37e6, 0x08}, {0x3800, 0x00}, {0x3801, 0x00}, {0x3802, 0x00}, {0x3803, 0x04},
    {0x3804, 0x07}, {0x3805, 0x8f}, {0x3806, 0x04}, {0x3807, 0x43}, {0x3808, 0x07}, {0x3809, 0x80},
    {0x380a, 0x04}, {0x380b, 0x38}, {0x380c, 0x08}, {0x380d, 0xe8}, {0x380e, 0x04}, {0x380f, 0x8c},
    {0x3810, 0x00}, {0x3811, 0x07}, {0x3812, 0x00}, {0x3813, 0x04}, {0x3814, 0x01}, {0x3815, 0x01},
    {0x3816, 0x01}, {0x3817, 0x01}, {0x3820, 0xa0}, {0x3821, 0x00}, {0x3822, 0x80}, {0x3823, 0x08},
    {0x3824, 0x00}, {0x3825, 0x20}, {0x3826, 0x00}, {0x3827, 0x08}, {0x382a, 0x00}, {0x382b, 0x08},
    {0x382d, 0x00}, {0x382e, 0x00}, {0x382f, 0x23}, {0x3834, 0x00}, {0x3839, 0x00}, {0x383a, 0xd1},
    {0x383e, 0x03}, {0x393d, 0x29}, {0x393f, 0x6e}, {0x394b, 0x06}, {0x394c, 0x06}, {0x394d, 0x08},
    {0x394e, 0x0a}, {0x394f, 0x01}, {0x3950, 0x01}, {0x3951, 0x01}, {0x3952, 0x01}, {0x3953, 0x01},
    {0x3954, 0x01}, {0x3955, 0x01}, {0x3956, 0x01}, {0x3957, 0x0e}, {0x3958, 0x08}, {0x3959, 0x08},
    {0x395a, 0x08}, {0x395b, 0x13}, {0x395c, 0x09}, {0x395d, 0x05}, {0x395e, 0x02}, {0x395f, 0x00},
    {0x395f, 0x00}, {0x3960, 0x00}, {0x3961, 0x00}, {0x3962, 0x00}, {0x3963, 0x00}, {0x3964, 0x00},
    {0x3965, 0x00}, {0x3966, 0x00}, {0x3967, 0x00}, {0x3968, 0x01}, {0x3969, 0x01}, {0x396a, 0x01},
    {0x396b, 0x01}, {0x396c, 0x10}, {0x396d, 0xf0}, {0x396e, 0x11}, {0x396f, 0x00}, {0x3970, 0x37},
    {0x3971, 0x37}, {0x3972, 0x37}, {0x3973, 0x37}, {0x3974, 0x00}, {0x3975, 0x3c}, {0x3976, 0x3c},
    {0x3977, 0x3c}, {0x3978, 0x3c}, {0x3c00, 0x0f}, {0x3c20, 0x01}, {0x3c21, 0x08}, {0x3f00, 0x8b},
    {0x3f02, 0x0f}, {0x4000, 0xc3}, {0x4001, 0xe0}, {0x4002, 0x00}, {0x4003, 0x40}, {0x4008, 0x04},
    {0x4009, 0x23}, {0x400a, 0x04}, {0x400b, 0x01}, {0x4041, 0x20}, {0x4077, 0x06}, {0x4078, 0x00},
    {0x4079, 0x1a}, {0x407a, 0x7f}, {0x407b, 0x01}, {0x4080, 0x03}, {0x4081, 0x84}, {0x4308, 0x03},
    {0x4309, 0xff}, {0x430d, 0x00}, {0x4500, 0x07}, {0x4501, 0x00}, {0x4503, 0x00}, {0x450a, 0x04},
    {0x450e, 0x00}, {0x450f, 0x00}, {0x4800, 0x64}, {0x4806, 0x00}, {0x4813, 0x00}, {0x4815, 0x40},
    {0x4816, 0x12}, {0x481f, 0x30}, {0x4837, 0x14}, {0x4857, 0x05}, {0x4884, 0x04}, {0x4900, 0x00},
    {0x4901, 0x00}, {0x4902, 0x01}, {0x4d00, 0x03}, {0x4d01, 0xd8}, {0x4d02, 0xba}, {0x4d03, 0xa0},
    {0x4d04, 0xb7}, {0x4d05, 0x34}, {0x4d0d, 0x00}, {0x5000, 0xfd}, {0x5001, 0x50}, {0x5006, 0x00},
    {0x5080, 0x40}, {0x5181, 0x2b}, {0x5202, 0xa3}, {0x5206, 0x01}, {0x5207, 0x00}, {0x520a, 0x01},
    {0x520b, 0x00}, {0x4f00, 0x01},
};
// SPDX-SnippetEnd

static SemaphoreHandle_t busy; // one user of the camera at a time: /camera.jpg or the scan screen
static SemaphoreHandle_t frame_done;
// While streaming, the CSI DMA writes the frames into these two in turn, so the one
// finished last stays whole for a frame's time while the next goes into the other.
static uint8_t *volatile ring[2];
static volatile int ring_next;
static uint8_t *volatile latest; // the frame finished last
static volatile uint32_t csi_errors, csi_error_bits, frames_seen;

static char last[400] = "not used since the start";
static char last_preview[300] = "not used since the start";

// where the exposure ended last time, so the next start begins close to it
static uint32_t last_exposure = 1000, last_gain = GAIN_ONE * 2;
static isp_wbg_gain_t last_wb = {.gain_r = 256, .gain_g = 256, .gain_b = 256}; // 256 is 1x

static esp_err_t sensor_write(i2c_master_dev_handle_t dev, uint16_t reg, uint8_t val) {
  uint8_t buf[3] = {reg >> 8, reg & 0xFF, val};
  return i2c_master_transmit(dev, buf, sizeof(buf), 50);
}

static esp_err_t sensor_read(i2c_master_dev_handle_t dev, uint16_t reg, uint8_t *val) {
  uint8_t buf[2] = {reg >> 8, reg & 0xFF};
  return i2c_master_transmit_receive(dev, buf, sizeof(buf), val, 1, 50);
}

static esp_err_t sensor_set_exposure(i2c_master_dev_handle_t dev, uint32_t lines, uint32_t gain) {
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x3501, lines >> 8), TAG, "exposure");
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x3502, lines & 0xFF), TAG, "exposure");
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x3508, gain >> 8), TAG, "gain");
  return sensor_write(dev, 0x3509, gain & 0xF0);
}

static esp_err_t sensor_init(i2c_master_dev_handle_t dev, uint16_t vts) {
  uint8_t hi = 0, lo = 0;
  ESP_RETURN_ON_ERROR(sensor_read(dev, 0x300A, &hi), TAG, "reading the id");
  ESP_RETURN_ON_ERROR(sensor_read(dev, 0x300B, &lo), TAG, "reading the id");
  ESP_RETURN_ON_FALSE(hi == 0x56 && lo == 0x02, ESP_ERR_NOT_FOUND, TAG, "id 0x%02X%02X isn't an OV02C10", hi, lo);
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x0103, 0x01), TAG, "software reset");
  vTaskDelay(pdMS_TO_TICKS(10));
  for (size_t i = 0; i < sizeof(mode_1080p) / sizeof(mode_1080p[0]); i++) {
    esp_err_t err = sensor_write(dev, mode_1080p[i].reg, mode_1080p[i].val);
    ESP_RETURN_ON_ERROR(err, TAG, "writing 0x%04X", mode_1080p[i].reg);
  }
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x380E, vts >> 8), TAG, "VTS");
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x380F, vts & 0xFF), TAG, "VTS");
  // black at 0 rather than the table's 64 (of 1023), so the gamma curve doesn't lift it to grey
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x4002, 0x00), TAG, "black level");
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x4003, 0x00), TAG, "black level");
  // digital gain 1x
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x350A, 0x01), TAG, "digital gain");
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x350B, 0x00), TAG, "digital gain");
  return sensor_write(dev, 0x350C, 0x00);
}

static bool IRAM_ATTR on_new_trans(esp_cam_ctlr_handle_t handle, esp_cam_ctlr_trans_t *trans, void *arg) {
  trans->buffer = ring[ring_next];
  trans->buflen = CAM_BYTES;
  trans->received_size = CAM_BYTES; // the driver syncs the cache over this size when it's done
  ring_next ^= 1;
  return false;
}

static bool IRAM_ATTR on_trans_done(esp_cam_ctlr_handle_t handle, esp_cam_ctlr_trans_t *trans, void *arg) {
  BaseType_t woken = pdFALSE;
  frames_seen = frames_seen + 1;
  latest = trans->buffer;
  xSemaphoreGiveFromISR(frame_done, &woken);
  return woken == pdTRUE;
}

static bool IRAM_ATTR on_csi_error(esp_cam_ctlr_handle_t handle, const esp_cam_ctlr_error_event_data_t *edata, void *arg) {
  csi_errors = csi_errors + 1;
  csi_error_bits = csi_error_bits | edata->csi_host_err_evts;
  return false;
}

/** The next frame to finish from now: whole until the one after it is done. */
static esp_err_t next_frame(uint8_t **frame) {
  xSemaphoreTake(frame_done, 0);
  if (xSemaphoreTake(frame_done, pdMS_TO_TICKS(1000)) != pdTRUE) return ESP_ERR_TIMEOUT;
  *frame = latest;
  return ESP_OK;
}

/** The sensor, CSI and ISP while streaming, and where the exposure stands. */
typedef struct {
  esp_ldo_channel_handle_t ldo;
  i2c_master_dev_handle_t dev;
  esp_cam_ctlr_handle_t csi;
  isp_proc_handle_t isp;
  bool csi_enabled, csi_started, isp_enabled, streaming;
  uint32_t exposure, gain;
  isp_wbg_gain_t wb;
  const char *step; // what was being done, for an error
} session_t;

static uint32_t gamma_curve(uint32_t x) {
  if (x >= 256) return 256;
  uint32_t y = (uint32_t)(255.0 * pow(x / 256.0, 1 / 2.2) + 0.5);
  return y > 255 ? 255 : y;
}

static void free_ring(void) {
  for (int i = 0; i < 2; i++) {
    free(ring[i]);
    ring[i] = NULL;
  }
}

/** Stops streaming and powers everything down; ring buffers stay for the caller to free. */
static void session_close(session_t *s) {
  if (s->streaming) sensor_write(s->dev, 0x0100, 0x00);
  if (s->csi_started) esp_cam_ctlr_stop(s->csi);
  if (s->csi_enabled) esp_cam_ctlr_disable(s->csi);
  if (s->isp_enabled) esp_isp_disable(s->isp);
  if (s->isp) esp_isp_del_processor(s->isp);
  if (s->csi) esp_cam_ctlr_del(s->csi);
  if (s->ldo) esp_ldo_release_channel(s->ldo);
  if (s->dev) i2c_master_bus_rm_device(s->dev);
  if (s->streaming) {
    last_exposure = s->exposure;
    last_gain = s->gain;
    last_wb = s->wb;
  }
  s->streaming = s->csi_started = s->csi_enabled = s->isp_enabled = false;
  s->isp = NULL;
  s->csi = NULL;
  s->ldo = NULL;
  s->dev = NULL;
}

/** Powers up the sensor with vts lines a frame and streams into the two ring buffers. */
static esp_err_t session_open(session_t *s, uint16_t vts) {
  esp_err_t err = ESP_OK;
  memset(s, 0, sizeof(*s));
  s->exposure = last_exposure;
  s->gain = last_gain;
  s->wb = last_wb;
  csi_errors = 0, csi_error_bits = 0, frames_seen = 0;

#define STEP(name, call)                     \
  do {                                       \
    s->step = name;                          \
    if ((err = (call)) != ESP_OK) return err; \
  } while (0)

  s->step = "frame buffers";
  jpeg_encode_memory_alloc_cfg_t in_mem = {.buffer_direction = JPEG_ENC_ALLOC_INPUT_BUFFER};
  size_t size = 0;
  for (int i = 0; i < 2; i++) {
    // aligned for the DMA, and usable as the JPEG encoder's input
    if (!ring[i]) ring[i] = jpeg_alloc_encoder_mem(CAM_BYTES, &in_mem, &size);
    if (!ring[i]) return ESP_ERR_NO_MEM;
  }
  ring_next = 0;
  latest = NULL;

  i2c_master_bus_handle_t bus = board_i2c();
  s->step = "I2C bus";
  if (!bus) return ESP_ERR_INVALID_STATE;
  i2c_device_config_t dev_config = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = CAM_ADDR, .scl_speed_hz = 400000};
  STEP("adding the sensor", i2c_master_bus_add_device(bus, &dev_config, &s->dev));
  STEP("sensor init", sensor_init(s->dev, vts));

  esp_ldo_channel_config_t ldo_config = {.chan_id = PHY_LDO_CHANNEL, .voltage_mv = PHY_LDO_MV};
  STEP("CSI PHY power", esp_ldo_acquire_channel(&ldo_config, &s->ldo));

  esp_cam_ctlr_csi_config_t csi_config = {
      .ctlr_id = 0,
      .h_res = CAM_WIDTH,
      .v_res = CAM_HEIGHT,
      .data_lane_num = CAM_LANES,
      .lane_bit_rate_mbps = CAM_LANE_MBPS,
      // the ISP turns the RAW10 into RGB565 before the CSI bridge's DMA sees it
      .input_data_color_type = CAM_CTLR_COLOR_RGB565,
      .output_data_color_type = CAM_CTLR_COLOR_RGB565,
      .queue_items = 1,
      .bk_buffer_dis = 1, // every frame goes into the ring, no third 4 MB buffer
  };
  STEP("CSI controller", esp_cam_new_csi_ctlr(&csi_config, &s->csi));
  esp_cam_ctlr_evt_cbs_t cbs = {.on_get_new_trans = on_new_trans, .on_trans_finished = on_trans_done, .on_error = on_csi_error};
  STEP("CSI callbacks", esp_cam_ctlr_register_event_callbacks(s->csi, &cbs, NULL));
  STEP("CSI enable", esp_cam_ctlr_enable(s->csi));
  s->csi_enabled = true;

  esp_isp_processor_cfg_t isp_config = {
      .clk_src = ISP_CLK_SRC_PLL160,
      .clk_hz = 160 * 1000 * 1000,
      .input_data_source = ISP_INPUT_DATA_SOURCE_CSI,
      .input_data_color_type = ISP_COLOR_RAW10,
      .output_data_color_type = ISP_COLOR_RGB565,
      .has_line_start_packet = true, // 0x4800 = 0x64 in the table: line sync on
      .has_line_end_packet = true,
      .h_res = CAM_WIDTH,
      .v_res = CAM_HEIGHT,
      .bayer_order = COLOR_RAW_ELEMENT_ORDER_GBRG,
  };
  STEP("ISP", esp_isp_new_processor(&isp_config, &s->isp));
  esp_isp_demosaic_config_t demosaic = {.grad_ratio = {.integer = 2}};
  STEP("ISP demosaic", esp_isp_demosaic_configure(s->isp, &demosaic));
  STEP("ISP demosaic", esp_isp_demosaic_enable(s->isp));
  isp_gamma_curve_points_t curve;
  STEP("ISP gamma", esp_isp_gamma_fill_curve_points(gamma_curve, &curve));
  STEP("ISP gamma", esp_isp_gamma_configure(s->isp, COLOR_COMPONENT_R, &curve));
  STEP("ISP gamma", esp_isp_gamma_configure(s->isp, COLOR_COMPONENT_G, &curve));
  STEP("ISP gamma", esp_isp_gamma_configure(s->isp, COLOR_COMPONENT_B, &curve));
  STEP("ISP gamma", esp_isp_gamma_enable(s->isp));
  esp_isp_wbg_config_t wbg_config = {.flags.update_once_configured = 1}; // no waiting for a frame boundary
  STEP("ISP white balance", esp_isp_wbg_configure(s->isp, &wbg_config));
  STEP("ISP white balance", esp_isp_wbg_enable(s->isp));
  STEP("ISP white balance", esp_isp_wbg_set_wb_gain(s->isp, s->wb));
  STEP("ISP enable", esp_isp_enable(s->isp));
  s->isp_enabled = true;

  STEP("CSI start", esp_cam_ctlr_start(s->csi));
  s->csi_started = true;

  STEP("exposure", sensor_set_exposure(s->dev, s->exposure, s->gain));
  STEP("stream on", sensor_write(s->dev, 0x0100, 0x01));
  s->streaming = true;
  return ESP_OK;
#undef STEP
}

typedef struct {
  uint32_t luma, r, g, b, clipped_permille;
} stats_t;

static stats_t measure(const uint8_t *frame) {
  const uint16_t *px = (const uint16_t *)frame;
  uint64_t r = 0, g = 0, b = 0, y = 0;
  uint32_t n = 0, clipped = 0;
  for (int row = 4; row < CAM_HEIGHT; row += 8) {
    for (int col = 4; col < CAM_WIDTH; col += 8) {
      uint16_t p = px[row * CAM_WIDTH + col];
      uint32_t pr = (p >> 11) << 3, pg = ((p >> 5) & 0x3F) << 2, pb = (p & 0x1F) << 3;
      uint32_t l = (pr * 77 + pg * 150 + pb * 29) >> 8;
      r += pr, g += pg, b += pb, y += l, n++;
      if (l >= 245) clipped++;
    }
  }
  return (stats_t){y / n, r / n, g / n, b / n, clipped * 1000 / n};
}

/**
 * One round of software auto exposure and grey-world white balance from a frame's
 * statistics, the sensor having none of its own. max_ratio limits one exposure step.
 * Sets *settled when exposure and colour are where they should be; a new exposure
 * shows two frames later.
 */
static esp_err_t auto_expose(session_t *s, const stats_t *st, double max_ratio, bool *settled) {
  // grey world white balance, in linear terms (before the gamma curve)
  double lr = pow(st->r / 255.0, 2.2), lg = pow(st->g / 255.0, 2.2), lb = pow(st->b / 255.0, 2.2);
  bool wb_off = lr > 0 && lb > 0 && (lg / lr > 1.06 || lg / lr < 0.94 || lg / lb > 1.06 || lg / lb < 0.94);
  if (wb_off) {
    s->wb.gain_r = s->wb.gain_r * (lr > 0 ? lg / lr : 1) + 0.5;
    s->wb.gain_b = s->wb.gain_b * (lb > 0 ? lg / lb : 1) + 0.5;
    if (s->wb.gain_r < 128) s->wb.gain_r = 128;
    if (s->wb.gain_r > 1024) s->wb.gain_r = 1024;
    if (s->wb.gain_b < 128) s->wb.gain_b = 128;
    if (s->wb.gain_b > 1024) s->wb.gain_b = 1024;
    ESP_RETURN_ON_ERROR(esp_isp_wbg_set_wb_gain(s->isp, s->wb), TAG, "white balance");
  }
  bool exposed = st->luma > AE_TARGET * 85 / 100 && st->luma < AE_TARGET * 115 / 100;
  *settled = exposed && !wb_off;
  if (exposed) return ESP_OK;
  uint64_t total = (uint64_t)s->exposure * s->gain;
  // the gamma curve flattens the response: correct by the square of the ratio, gently
  double ratio = (double)AE_TARGET / (st->luma ? st->luma : 1);
  ratio = pow(ratio, 2.2);
  if (ratio > max_ratio) ratio = max_ratio;
  if (ratio < 1 / max_ratio) ratio = 1 / max_ratio;
  total = (uint64_t)(total * ratio);
  if (total < 4 * GAIN_ONE) total = 4 * GAIN_ONE;
  uint32_t exposure = total / GAIN_ONE, gain = GAIN_ONE;
  if (exposure > EXPOSURE_MAX) {
    exposure = EXPOSURE_MAX;
    gain = total / EXPOSURE_MAX;
    if (gain > GAIN_MAX) gain = GAIN_MAX;
  }
  if (exposure == s->exposure && (gain & 0xFF0) == (s->gain & 0xFF0)) return ESP_OK; // at a limit
  s->exposure = exposure;
  s->gain = gain;
  return sensor_set_exposure(s->dev, exposure, gain);
}

static void describe_exposure(const session_t *s, const stats_t *st, char *text, size_t size) {
  snprintf(text, size, "exposure %lu lines (%.1f ms), analog gain %.2fx, mean luma %lu (R %lu G %lu B %lu), %lu permille clipped, white balance R %.2f B %.2f",
           s->exposure, s->exposure * 2280.0 / 79.6e3, s->gain / 256.0, st->luma, st->r, st->g, st->b,
           st->clipped_permille, s->wb.gain_r / 256.0, s->wb.gain_b / 256.0);
}

/** Streams, settles the exposure and leaves the last frame in *frame, one of the ring. */
static esp_err_t capture(uint8_t **frame, char *info, size_t info_size) {
  session_t s;
  esp_err_t err = session_open(&s, CAM_VTS);
  stats_t st = {0};
  int round = 0;
  for (; err == ESP_OK && round < AE_ROUNDS; round++) {
    s.step = round ? "frame" : "first frame";
    if ((err = next_frame(frame)) != ESP_OK) break;
    if (round == 0) continue; // the first one is from before the exposure settled
    st = measure(*frame);
    ESP_LOGI(TAG, "round %d: exposure %lu, gain 0x%03lX, luma %lu, clipped %lu permille", round, s.exposure, s.gain,
             st.luma, st.clipped_permille);
    bool settled;
    s.step = "exposure";
    if ((err = auto_expose(&s, &st, 16, &settled)) != ESP_OK) break;
    if (settled || round == AE_ROUNDS - 1) break;
    s.step = "frame";
    if ((err = next_frame(frame)) != ESP_OK) break; // one frame in which the new values take effect
  }
  // stopped at once: the frame stays whole while the next one would go into the other buffer
  session_close(&s);
  if (err == ESP_OK) {
    char exposure[200];
    describe_exposure(&s, &st, exposure, sizeof(exposure));
    snprintf(info, info_size, "%s, %d rounds", exposure, round);
  } else {
    snprintf(info, info_size, "failed at %s: %s", s.step, esp_err_to_name(err));
  }
  return err;
}

// The camera is fixed to the panel, so when the screens are turned the other way round
// (DISPLAY_ROTATION 90 instead of 270, for a display mounted the other way up), its
// pictures have to turn by another 180 degrees to stay upright.
#define CAM_TURNED (DISPLAY_ROTATION == 90)

/**
 * The sensor sits turned and mirrored against the screen: turns the frame upright for
 * someone facing the display. The result is portrait, CAM_HEIGHT wide and CAM_WIDTH high:
 * a transverse (mirrored along the anti-diagonal) for DISPLAY_ROTATION 270, a transpose
 * (along the diagonal, the same turned by 180 degrees) for 90.
 */
static void upright(const uint16_t *in, uint16_t *out) {
  for (int r = 0; r < CAM_WIDTH; r++) {
    const uint16_t *column = in + (CAM_TURNED ? r : CAM_WIDTH - 1 - r);
    uint16_t *row = out + (size_t)r * CAM_HEIGHT;
    for (int c = 0; c < CAM_HEIGHT; c++) {
      row[c] = column[(size_t)(CAM_TURNED ? c : CAM_HEIGHT - 1 - c) * CAM_WIDTH];
    }
  }
}

/**
 * The frame turned upright like upright(), shrunk to PREVIEW_W x PREVIEW_H with each
 * pixel the mean of a 2x2 block, and its statistics. Walks the frame along its rows, so
 * it reads only the rows it needs, about half the frame. mirror: flipped left to right, as
 * the live preview shows it, so moving the bag feels like holding it up to a mirror.
 */
static stats_t shrink(const uint16_t *in, uint16_t *out, bool mirror) {
  // like upright(): walking the result forwards walks the frame backwards, or forwards
  // when turned; each pixel is read with its neighbour one step further along
  const int step = CAM_TURNED ? 1 : -1;
  static uint16_t columns[PREVIEW_H]; // the frame's column for each row of the result
  static bool have_columns;
  if (!have_columns) {
    for (int y = 0; y < PREVIEW_H; y++) {
      int u = y * CAM_WIDTH / PREVIEW_H;
      columns[y] = CAM_TURNED ? u : CAM_WIDTH - 1 - u;
    }
    have_columns = true;
  }
  uint64_t sr = 0, sg = 0, sb = 0, sy = 0;
  uint32_t clipped = 0;
  for (int x = 0; x < PREVIEW_W; x++) {
    // the result's column x is the frame's row CAM_HEIGHT - 1 - c (c when turned), read
    // with the next one along
    int c = x * CAM_HEIGHT / PREVIEW_W;
    const uint16_t *row0 = in + (size_t)(CAM_TURNED ? c : CAM_HEIGHT - 1 - c) * CAM_WIDTH;
    const uint16_t *row1 = row0 + step * CAM_WIDTH;
    uint16_t *col = out + (mirror ? PREVIEW_W - 1 - x : x);
    for (int y = 0; y < PREVIEW_H; y++) {
      int u = columns[y];
      uint16_t a = row0[u], b = row0[u + step], d = row1[u], e = row1[u + step];
      uint32_t r = (a >> 11) + (b >> 11) + (d >> 11) + (e >> 11);                                 // 4 x 5 bits
      uint32_t g = ((a >> 5) & 0x3F) + ((b >> 5) & 0x3F) + ((d >> 5) & 0x3F) + ((e >> 5) & 0x3F); // 4 x 6 bits
      uint32_t bl = (a & 0x1F) + (b & 0x1F) + (d & 0x1F) + (e & 0x1F);
      col[y * PREVIEW_W] = (uint16_t)(((r >> 2) << 11) | ((g >> 2) << 5) | (bl >> 2));
      uint32_t r8 = r << 1, g8 = g, b8 = bl << 1; // 0-255 like measure()
      uint32_t l = (r8 * 77 + g8 * 150 + b8 * 29) >> 8;
      sr += r8, sg += g8, sb += b8, sy += l;
      if (l >= 245) clipped++;
    }
  }
  uint32_t n = PREVIEW_W * PREVIEW_H;
  return (stats_t){sy / n, sr / n, sg / n, sb / n, clipped * 1000 / n};
}

static esp_err_t encode(const uint8_t *frame, uint8_t **jpeg, size_t *size) {
  jpeg_encoder_handle_t encoder;
  jpeg_encode_engine_cfg_t engine = {.timeout_ms = 2000};
  ESP_RETURN_ON_ERROR(jpeg_new_encoder_engine(&engine, &encoder), TAG, "JPEG engine");
  jpeg_encode_memory_alloc_cfg_t out_mem = {.buffer_direction = JPEG_ENC_ALLOC_OUTPUT_BUFFER};
  size_t out_size = 0;
  uint8_t *out = jpeg_alloc_encoder_mem(CAM_BYTES / 2, &out_mem, &out_size);
  esp_err_t err = ESP_ERR_NO_MEM;
  if (out) {
    jpeg_encode_cfg_t config = {
        .width = CAM_HEIGHT, // portrait, see upright()
        .height = CAM_WIDTH,
        .src_type = JPEG_ENCODE_IN_FORMAT_RGB565,
        .sub_sample = JPEG_DOWN_SAMPLING_YUV422,
        .image_quality = JPEG_QUALITY,
    };
    uint32_t written = 0;
    err = jpeg_encoder_process(encoder, &config, frame, CAM_BYTES, out, out_size, &written);
    if (err == ESP_OK) {
      *jpeg = out;
      *size = written;
    } else {
      free(out);
    }
  }
  jpeg_del_encoder_engine(encoder);
  return err;
}

/** Turns a frame upright and encodes it; the frame's buffer becomes the turned one's. */
static esp_err_t to_jpeg(const uint8_t *frame, uint8_t **jpeg, size_t *size, char *info, size_t info_size) {
  jpeg_encode_memory_alloc_cfg_t in_mem = {.buffer_direction = JPEG_ENC_ALLOC_INPUT_BUFFER};
  size_t turned_size = 0;
  uint8_t *turned = jpeg_alloc_encoder_mem(CAM_BYTES, &in_mem, &turned_size);
  if (!turned) {
    snprintf(info, info_size, "no memory to turn the frame");
    return ESP_ERR_NO_MEM;
  }
  upright((const uint16_t *)frame, (uint16_t *)turned);
  esp_err_t err = encode(turned, jpeg, size);
  if (err != ESP_OK) snprintf(info, info_size, "JPEG encoding failed: %s", esp_err_to_name(err));
  free(turned);
  return err;
}

static esp_err_t camera_get(httpd_req_t *req) {
  if (!ota_password_ok(req)) return ESP_OK;
  if (xSemaphoreTake(busy, 0) != pdTRUE) {
    httpd_resp_set_status(req, "503 Service Unavailable");
    return httpd_resp_sendstr(req, "The camera is busy (the scan screen may be using it).\n");
  }
  int64_t start = esp_timer_get_time();
  char info[256] = "";
  uint8_t *jpeg = NULL, *frame = NULL;
  size_t jpeg_size = 0;
  esp_err_t err = capture(&frame, info, sizeof(info));
  if (err == ESP_OK) {
    // the other half of the ring isn't needed any more: 4 MB back before turning
    for (int i = 0; i < 2; i++) {
      if (ring[i] != frame) {
        free(ring[i]);
        ring[i] = NULL;
      }
    }
    err = to_jpeg(frame, &jpeg, &jpeg_size, info, sizeof(info));
  }
  free_ring();
  uint32_t ms = (esp_timer_get_time() - start) / 1000;
  snprintf(last, sizeof(last), "%s at %lld s: %s; %lu frames, %lu CSI errors (0x%02lX), %lu ms, JPEG %u bytes",
           err == ESP_OK ? "ok" : "FAILED", esp_timer_get_time() / 1000000, info, frames_seen, csi_errors,
           csi_error_bits, ms, (unsigned)jpeg_size);
  ESP_LOGI(TAG, "%s", last);
  xSemaphoreGive(busy);

  if (err != ESP_OK) {
    httpd_resp_set_status(req, "500 Internal Server Error");
    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, last);
    return ESP_OK;
  }
  httpd_resp_set_type(req, "image/jpeg");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  err = httpd_resp_send(req, (const char *)jpeg, jpeg_size);
  free(jpeg);
  return err;
}

// The live picture for the scan screen, run by the camera task. The app asks for a
// session; it runs while camera_preview_stop() or a newer session hasn't replaced it.
static TaskHandle_t task;
static volatile uint32_t wanted;  // the session asked for, 0 for none
static volatile uint32_t take_in; // the session whose photo was asked for
static uint32_t sessions;         // the last session handed out
static camera_event_cb_t on_event;
static lv_image_dsc_t pictures[3]; // two for the live picture in turn, one for the photo

static lv_image_dsc_t *picture(int i) {
  lv_image_dsc_t *dsc = &pictures[i];
  if (!dsc->data) {
    uint8_t *px = heap_caps_malloc(PREVIEW_W * PREVIEW_H * 2, MALLOC_CAP_SPIRAM);
    if (!px) return NULL;
    dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc->header.cf = LV_COLOR_FORMAT_RGB565;
    dsc->header.w = PREVIEW_W;
    dsc->header.h = PREVIEW_H;
    dsc->header.stride = PREVIEW_W * 2;
    dsc->data_size = PREVIEW_W * PREVIEW_H * 2;
    dsc->data = px;
  }
  return dsc;
}

static void emit(camera_event_t *event, uint32_t session) {
  event->session = session;
  if (on_event) on_event(event);
}

static void fail(uint32_t session, const char *error) {
  camera_event_t event = {.kind = CAMERA_FAILED, .error = error};
  emit(&event, session);
}

static void run_preview(uint32_t id) {
  if (xSemaphoreTake(busy, pdMS_TO_TICKS(5000)) != pdTRUE) {
    fail(id, "The camera is busy with a photo for the web page, try again.");
    return;
  }
  int64_t start = esp_timer_get_time();
  char error[96] = "";
  session_t s = {.step = "memory for the pictures"};
  stats_t st = {0};
  uint32_t shown = 0, timeouts = 0;
  bool photo = false;
  esp_err_t err = picture(0) && picture(1) && picture(2) ? session_open(&s, PREVIEW_VTS) : ESP_ERR_NO_MEM;
  if (err != ESP_OK) snprintf(error, sizeof(error), "failed at %s: %s", s.step, esp_err_to_name(err));
  int since_change = 0, turn = 0;
  uint8_t *frame = NULL;
  while (err == ESP_OK && wanted == id) {
    if (next_frame(&frame) != ESP_OK) {
      if (++timeouts == 3) {
        err = ESP_ERR_TIMEOUT;
        snprintf(error, sizeof(error), "no picture from the camera");
      }
      continue;
    }
    if (take_in == id) {
      photo = true;
      break;
    }
    lv_image_dsc_t *pic = &pictures[turn];
    st = shrink((const uint16_t *)frame, (uint16_t *)pic->data, true);
    if (++since_change >= 3) { // a new exposure shows two frames later
      bool settled;
      if ((err = auto_expose(&s, &st, 4, &settled)) != ESP_OK) {
        snprintf(error, sizeof(error), "exposure: %s", esp_err_to_name(err));
        break;
      }
      since_change = settled ? 2 : 0; // once settled, checked every frame
    }
    camera_event_t event = {.kind = CAMERA_FRAME, .image = pic};
    emit(&event, id);
    turn ^= 1;
    shown++;
  }
  // stopped at once: the frame stays whole while the next one would go into the other buffer
  session_close(&s);
  int64_t streamed = esp_timer_get_time() - start;

  uint8_t *jpeg = NULL;
  size_t jpeg_size = 0;
  if (photo) {
    for (int i = 0; i < 2; i++) {
      if (ring[i] != frame) {
        free(ring[i]);
        ring[i] = NULL;
      }
    }
    char info[96] = "";
    err = to_jpeg(frame, &jpeg, &jpeg_size, info, sizeof(info));
    if (err == ESP_OK) {
      shrink((const uint16_t *)frame, (uint16_t *)pictures[2].data, false); // the photo as sent
    } else {
      snprintf(error, sizeof(error), "%s", info);
    }
  }
  free_ring();

  char exposure[200];
  describe_exposure(&s, &st, exposure, sizeof(exposure));
  snprintf(last_preview, sizeof(last_preview),
           "%s at %lld s: %lu pictures in %.1f s (%.1f a second), %lu frames, %lu CSI errors (0x%02lX), %s",
           err == ESP_OK ? "ok" : "FAILED", esp_timer_get_time() / 1000000, shown, streamed / 1e6,
           streamed > 0 ? shown * 1e6 / streamed : 0.0, frames_seen, csi_errors, csi_error_bits,
           error[0] ? error : exposure);
  if (photo && err == ESP_OK) {
    size_t used = strlen(last_preview);
    snprintf(last_preview + used, sizeof(last_preview) - used, "; photo taken, JPEG %u bytes", (unsigned)jpeg_size);
  }
  ESP_LOGI(TAG, "preview: %s", last_preview);
  xSemaphoreGive(busy);

  if (err != ESP_OK) {
    free(jpeg);
    fail(id, error);
  } else if (photo) {
    camera_event_t event = {.kind = CAMERA_PHOTO, .image = &pictures[2], .jpeg = jpeg, .jpeg_size = jpeg_size};
    emit(&event, id);
  }
}

static void camera_task(void *arg) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    uint32_t id = wanted;
    if (id) run_preview(id);
  }
}

uint32_t camera_preview_start(camera_event_cb_t cb) {
  on_event = cb;
  uint32_t id = ++sessions;
  if (!id) id = ++sessions;
  take_in = 0;
  wanted = id;
  if (task) xTaskNotifyGive(task);
  return id;
}

void camera_preview_stop(void) {
  wanted = 0;
}

void camera_take_photo(uint32_t session) {
  take_in = session;
}

void camera_describe(char *text, size_t size) {
  if (!bean_source_can_scan()) {
    snprintf(text, size, "camera: off (only used to scan bags for Open Beans)\n");
    return;
  }
  snprintf(text, size, "camera capture (GET /camera.jpg): %s\ncamera preview (scan screen): %s\n", last,
           last_preview);
}

void camera_register(httpd_handle_t server) {
  // the camera is only there to scan bags for Open Beans: without it, no task, no route
  if (!bean_source_can_scan()) return;
  busy = xSemaphoreCreateMutex();
  frame_done = xSemaphoreCreateBinary();
  // its stack in PSRAM: internal RAM is scarce, and this task never writes to flash
  xTaskCreateWithCaps(camera_task, "camera", 8192, NULL, 2, &task, MALLOC_CAP_SPIRAM);
  httpd_uri_t uri = {.uri = "/camera.jpg", .method = HTTP_GET, .handler = camera_get};
  httpd_register_uri_handler(server, &uri);
}
