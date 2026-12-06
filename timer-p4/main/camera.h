// The board's camera, an OmniVision OV02C10 on MIPI-CSI (2 lanes, RAW10): one still on
// demand, and a live picture with a photo for the scan screen. The sensor and the CSI/ISP
// are only powered up while used and stopped again afterwards, so the timer never
// depends on the camera.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_http_server.h"
#include "lvgl.h"

/**
 * Starts the camera task and registers GET /camera.jpg: one 1920x1080 frame, auto-exposed
 * in software, as JPEG, for requests with the OTA password in X-OTA-Password (401
 * otherwise). Does nothing when Open Beans isn't set up: the camera is only used to scan
 * bags, so it stays off then.
 */
void camera_register(httpd_handle_t server);

/** The last capture's and the last live picture's result, for /diag. */
void camera_describe(char *text, size_t size);

typedef enum {
  CAMERA_FRAME,  // a new live picture
  CAMERA_PHOTO,  // the photo asked for; the camera has stopped
  CAMERA_FAILED, // the camera couldn't start or stopped working; it has stopped
} camera_event_kind_t;

typedef struct {
  camera_event_kind_t kind;
  uint32_t session; // camera_preview_start()'s answer, to tell an old session's events
  // the live picture or the photo, upright, UI_SCAN_IMAGE_WIDTH x UI_SCAN_IMAGE_HEIGHT;
  // a live picture is drawn into until two pictures later, the photo until the next photo
  const lv_image_dsc_t *image;
  uint8_t *jpeg; // CAMERA_PHOTO: 1080x1920 upright, the receiver's to free()
  size_t jpeg_size;
  const char *error; // CAMERA_FAILED: what went wrong, for the screen
} camera_event_t;

/** Called from the camera task, without locks held. */
typedef void (*camera_event_cb_t)(const camera_event_t *event);

/**
 * Starts the live picture at 5 frames a second, auto-exposed as it runs, and returns its
 * session. Doesn't wait: the camera task powers the camera up and calls back with each
 * picture until camera_preview_stop() or the next start. While it runs, /camera.jpg
 * answers 503.
 */
uint32_t camera_preview_start(camera_event_cb_t cb);

/** Stops the live picture (the camera powers down within a frame); fine to call when stopped. */
void camera_preview_stop(void);

/** Takes the next frame as the photo, at full size, and stops the session. */
void camera_take_photo(uint32_t session);
