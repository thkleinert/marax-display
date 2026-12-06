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
#include "freertos/semphr.h"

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
#define EXPOSURE_MAX (CAM_VTS - 8)
#define GAIN_ONE 0x100   // analog gain in 0x3508-0x3509: 1x is 0x0100, 15.5x 0x0F80
#define GAIN_MAX 0xF80
#define AE_TARGET 105    // mean luma (0-255) to aim for
#define AE_ROUNDS 12

// The OV02C10's 2-lane RAW10 1920x1080 mode for a 24 MHz input clock, from the vendor's
// esp_cam_sensor driver (Apache-2.0, as published in github.com/verlab/presenca_carteirinha_ufmg
// include/camera/ov02c10_init_regs.h and github.com/sullb/esphome-p4-csi-camera).
// Bayer order GBRG with these window offsets. The software reset before it and stream on
// after it are written separately.
typedef struct {
  uint16_t reg;
  uint8_t val;
} reg_t;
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

static SemaphoreHandle_t busy;     // one capture at a time
static SemaphoreHandle_t frame_done;
static uint8_t *volatile want;     // the buffer the next frame should go into
static volatile uint32_t csi_errors, csi_error_bits, frames_seen;

static char last[400] = "not used since the start";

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

static esp_err_t sensor_init(i2c_master_dev_handle_t dev) {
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
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x380E, CAM_VTS >> 8), TAG, "VTS");
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x380F, CAM_VTS & 0xFF), TAG, "VTS");
  // black at 0 rather than the table's 64 (of 1023), so the gamma curve doesn't lift it to grey
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x4002, 0x00), TAG, "black level");
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x4003, 0x00), TAG, "black level");
  // digital gain 1x
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x350A, 0x01), TAG, "digital gain");
  ESP_RETURN_ON_ERROR(sensor_write(dev, 0x350B, 0x00), TAG, "digital gain");
  return sensor_write(dev, 0x350C, 0x00);
}

static bool IRAM_ATTR on_new_trans(esp_cam_ctlr_handle_t handle, esp_cam_ctlr_trans_t *trans, void *arg) {
  uint8_t *buffer = want;
  if (buffer) {
    want = NULL;
    trans->buffer = buffer;
    trans->buflen = CAM_BYTES;
    trans->received_size = CAM_BYTES; // the driver syncs the cache over this size when it's done
  }
  return false;
}

static bool IRAM_ATTR on_trans_done(esp_cam_ctlr_handle_t handle, esp_cam_ctlr_trans_t *trans, void *arg) {
  BaseType_t woken = pdFALSE;
  frames_seen = frames_seen + 1;
  xSemaphoreGiveFromISR(frame_done, &woken);
  return woken == pdTRUE;
}

static bool IRAM_ATTR on_csi_error(esp_cam_ctlr_handle_t handle, const esp_cam_ctlr_error_event_data_t *edata, void *arg) {
  csi_errors = csi_errors + 1;
  csi_error_bits = csi_error_bits | edata->csi_host_err_evts;
  return false;
}

/** Waits for one whole frame in buffer. */
static esp_err_t grab(uint8_t *buffer) {
  xSemaphoreTake(frame_done, 0);
  want = buffer;
  if (xSemaphoreTake(frame_done, pdMS_TO_TICKS(1000)) != pdTRUE) {
    want = NULL;
    return ESP_ERR_TIMEOUT;
  }
  return ESP_OK;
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

static uint32_t gamma_curve(uint32_t x) {
  if (x >= 256) return 256;
  uint32_t y = (uint32_t)(255.0 * pow(x / 256.0, 1 / 2.2) + 0.5);
  return y > 255 ? 255 : y;
}

/** Streams, settles the exposure and leaves the last frame in frame. */
static esp_err_t capture(uint8_t *frame, char *info, size_t info_size) {
  esp_err_t err = ESP_OK;
  esp_ldo_channel_handle_t ldo = NULL;
  i2c_master_dev_handle_t dev = NULL;
  esp_cam_ctlr_handle_t csi = NULL;
  isp_proc_handle_t isp = NULL;
  bool csi_enabled = false, csi_started = false, isp_enabled = false, streaming = false;
  const char *step = "";
  csi_errors = 0, csi_error_bits = 0, frames_seen = 0;

#define STEP(name, call)                    \
  do {                                      \
    step = name;                            \
    if ((err = (call)) != ESP_OK) goto out; \
  } while (0)

  i2c_master_bus_handle_t bus = board_i2c();
  step = "I2C bus";
  if (!bus) {
    err = ESP_ERR_INVALID_STATE;
    goto out;
  }
  i2c_device_config_t dev_config = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = CAM_ADDR, .scl_speed_hz = 400000};
  STEP("adding the sensor", i2c_master_bus_add_device(bus, &dev_config, &dev));
  STEP("sensor init", sensor_init(dev));

  esp_ldo_channel_config_t ldo_config = {.chan_id = PHY_LDO_CHANNEL, .voltage_mv = PHY_LDO_MV};
  STEP("CSI PHY power", esp_ldo_acquire_channel(&ldo_config, &ldo));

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
  };
  STEP("CSI controller", esp_cam_new_csi_ctlr(&csi_config, &csi));
  esp_cam_ctlr_evt_cbs_t cbs = {.on_get_new_trans = on_new_trans, .on_trans_finished = on_trans_done, .on_error = on_csi_error};
  STEP("CSI callbacks", esp_cam_ctlr_register_event_callbacks(csi, &cbs, NULL));
  STEP("CSI enable", esp_cam_ctlr_enable(csi));
  csi_enabled = true;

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
  STEP("ISP", esp_isp_new_processor(&isp_config, &isp));
  esp_isp_demosaic_config_t demosaic = {.grad_ratio = {.integer = 2}};
  STEP("ISP demosaic", esp_isp_demosaic_configure(isp, &demosaic));
  STEP("ISP demosaic", esp_isp_demosaic_enable(isp));
  isp_gamma_curve_points_t curve;
  STEP("ISP gamma", esp_isp_gamma_fill_curve_points(gamma_curve, &curve));
  STEP("ISP gamma", esp_isp_gamma_configure(isp, COLOR_COMPONENT_R, &curve));
  STEP("ISP gamma", esp_isp_gamma_configure(isp, COLOR_COMPONENT_G, &curve));
  STEP("ISP gamma", esp_isp_gamma_configure(isp, COLOR_COMPONENT_B, &curve));
  STEP("ISP gamma", esp_isp_gamma_enable(isp));
  esp_isp_wbg_config_t wbg_config = {.flags.update_once_configured = 1}; // no waiting for a frame boundary
  isp_wbg_gain_t wb = {.gain_r = 256, .gain_g = 256, .gain_b = 256}; // 256 is 1x
  STEP("ISP white balance", esp_isp_wbg_configure(isp, &wbg_config));
  STEP("ISP white balance", esp_isp_wbg_enable(isp));
  STEP("ISP white balance", esp_isp_wbg_set_wb_gain(isp, wb));
  STEP("ISP enable", esp_isp_enable(isp));
  isp_enabled = true;

  STEP("CSI start", esp_cam_ctlr_start(csi));
  csi_started = true;

  uint32_t exposure = 1000, gain = GAIN_ONE * 2;
  STEP("exposure", sensor_set_exposure(dev, exposure, gain));
  STEP("stream on", sensor_write(dev, 0x0100, 0x01));
  streaming = true;

  // no auto exposure in the sensor: measure, correct, and let two frames pass for it to apply
  stats_t s = {0};
  int round = 0;
  for (; round < AE_ROUNDS; round++) {
    STEP(round ? "frame" : "first frame", grab(frame));
    if (round == 0) continue; // the first one is from before the exposure settled
    s = measure(frame);
    ESP_LOGI(TAG, "round %d: exposure %lu, gain 0x%03lX, luma %lu, clipped %lu permille", round, exposure, gain,
             s.luma, s.clipped_permille);
    // grey world white balance, in linear terms (before the gamma curve)
    double lr = pow(s.r / 255.0, 2.2), lg = pow(s.g / 255.0, 2.2), lb = pow(s.b / 255.0, 2.2);
    bool wb_off = lr > 0 && lb > 0 && (lg / lr > 1.06 || lg / lr < 0.94 || lg / lb > 1.06 || lg / lb < 0.94);
    if (wb_off) {
      wb.gain_r = wb.gain_r * (lr > 0 ? lg / lr : 1) + 0.5;
      wb.gain_b = wb.gain_b * (lb > 0 ? lg / lb : 1) + 0.5;
      if (wb.gain_r < 128) wb.gain_r = 128;
      if (wb.gain_r > 1024) wb.gain_r = 1024;
      if (wb.gain_b < 128) wb.gain_b = 128;
      if (wb.gain_b > 1024) wb.gain_b = 1024;
      STEP("ISP white balance", esp_isp_wbg_set_wb_gain(isp, wb));
    }
    bool exposed = s.luma > AE_TARGET * 85 / 100 && s.luma < AE_TARGET * 115 / 100;
    if ((exposed && !wb_off) || round == AE_ROUNDS - 1) break;
    if (exposed) {
      STEP("frame", grab(frame)); // one frame in which the new gains take effect
      continue;
    }
    uint64_t total = (uint64_t)exposure * gain;
    // the gamma curve flattens the response: correct by the square of the ratio, gently
    double ratio = (double)AE_TARGET / (s.luma ? s.luma : 1);
    ratio = pow(ratio, 2.2);
    if (ratio > 16) ratio = 16;
    if (ratio < 1.0 / 16) ratio = 1.0 / 16;
    total = (uint64_t)(total * ratio);
    if (total < 4 * GAIN_ONE) total = 4 * GAIN_ONE;
    exposure = total / GAIN_ONE;
    gain = GAIN_ONE;
    if (exposure > EXPOSURE_MAX) {
      exposure = EXPOSURE_MAX;
      gain = total / EXPOSURE_MAX;
      if (gain > GAIN_MAX) gain = GAIN_MAX;
    }
    STEP("exposure", sensor_set_exposure(dev, exposure, gain));
    STEP("frame", grab(frame)); // one frame in which the new values take effect
  }
  snprintf(info, info_size, "exposure %lu lines (%.1f ms), analog gain %.2fx, mean luma %lu (R %lu G %lu B %lu), %lu permille clipped, white balance R %.2f B %.2f, %d rounds",
           exposure, exposure * 2280.0 / 79.6e3, gain / 256.0, s.luma, s.r, s.g, s.b, s.clipped_permille,
           wb.gain_r / 256.0, wb.gain_b / 256.0, round);

out:
  if (err != ESP_OK) {
    snprintf(info, info_size, "failed at %s: %s", step, esp_err_to_name(err));
  }
  if (streaming) sensor_write(dev, 0x0100, 0x00);
  if (csi_started) esp_cam_ctlr_stop(csi);
  if (csi_enabled) esp_cam_ctlr_disable(csi);
  if (isp_enabled) esp_isp_disable(isp);
  if (isp) esp_isp_del_processor(isp);
  if (csi) esp_cam_ctlr_del(csi);
  if (ldo) esp_ldo_release_channel(ldo);
  if (dev) i2c_master_bus_rm_device(dev);
  return err;
#undef STEP
}

/**
 * The sensor sits turned and mirrored against the screen: turns the frame upright for
 * someone facing the display. The result is portrait, CAM_HEIGHT wide and CAM_WIDTH high
 * (a transverse: mirrored along the anti-diagonal).
 */
static void upright(const uint16_t *in, uint16_t *out) {
  for (int r = 0; r < CAM_WIDTH; r++) {
    const uint16_t *column = in + (CAM_WIDTH - 1 - r);
    uint16_t *row = out + (size_t)r * CAM_HEIGHT;
    for (int c = 0; c < CAM_HEIGHT; c++) row[c] = column[(size_t)(CAM_HEIGHT - 1 - c) * CAM_WIDTH];
  }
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
        .image_quality = 90,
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

static esp_err_t camera_get(httpd_req_t *req) {
  if (xSemaphoreTake(busy, 0) != pdTRUE) {
    httpd_resp_set_status(req, "503 Service Unavailable");
    return httpd_resp_sendstr(req, "The camera is busy.\n");
  }
  int64_t start = esp_timer_get_time();
  char info[256] = "";
  uint8_t *jpeg = NULL;
  size_t jpeg_size = 0;
  jpeg_encode_memory_alloc_cfg_t in_mem = {.buffer_direction = JPEG_ENC_ALLOC_INPUT_BUFFER};
  size_t frame_size = 0;
  uint8_t *frame = jpeg_alloc_encoder_mem(CAM_BYTES, &in_mem, &frame_size);
  esp_err_t err = frame ? capture(frame, info, sizeof(info)) : ESP_ERR_NO_MEM;
  if (!frame) snprintf(info, sizeof(info), "no memory for the frame");
  uint8_t *turned = NULL;
  if (err == ESP_OK) {
    turned = jpeg_alloc_encoder_mem(CAM_BYTES, &in_mem, &frame_size);
    if (!turned) {
      err = ESP_ERR_NO_MEM;
      snprintf(info, sizeof(info), "no memory to turn the frame");
    }
  }
  if (err == ESP_OK) {
    upright((const uint16_t *)frame, (uint16_t *)turned);
    free(frame);
    frame = NULL;
    err = encode(turned, &jpeg, &jpeg_size);
    if (err != ESP_OK) snprintf(info, sizeof(info), "JPEG encoding failed: %s", esp_err_to_name(err));
  }
  free(frame);
  free(turned);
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

void camera_describe(char *text, size_t size) {
  snprintf(text, size, "camera capture (GET /camera.jpg): %s\n", last);
}

void camera_register(httpd_handle_t server) {
  busy = xSemaphoreCreateMutex();
  frame_done = xSemaphoreCreateBinary();
  httpd_uri_t uri = {.uri = "/camera.jpg", .method = HTTP_GET, .handler = camera_get};
  httpd_register_uri_handler(server, &uri);
}
