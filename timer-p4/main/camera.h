// The board's camera, an OmniVision OV02C10 on MIPI-CSI (2 lanes, RAW10): one still on
// demand. The sensor and the CSI/ISP are only powered up for a capture and stopped again
// afterwards, so the timer never depends on the camera.
#pragma once

#include <stddef.h>

#include "esp_http_server.h"

/** Registers GET /camera.jpg: one 1920x1080 frame, auto-exposed in software, as JPEG. */
void camera_register(httpd_handle_t server);

/** The last capture's result, for /diag. */
void camera_describe(char *text, size_t size);
