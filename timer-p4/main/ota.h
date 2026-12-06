// Updates over WiFi: POST a new build to http://marax-display.local/ota with the
// password from secrets.h (tools/ota-p4.sh does it). A new build that doesn't reach the
// network within OTA_CONFIRM_SECONDS restarts, and the board goes back to the old one.
#pragma once

#include <stdbool.h>

#include "esp_http_server.h"

#define OTA_CONFIRM_SECONDS 90

/**
 * Starts the web server: the timer page (web.cpp), GET /diag for the wiring and sync, POST
 * /ota for an update, and GET /camera.jpg (camera.c) when Open Beans is set up.
 */
void ota_start(void);

/**
 * Whether the request carries the OTA password from secrets.h in an X-OTA-Password
 * header, compared in constant time. When it doesn't, answers 401 and returns false.
 */
bool ota_password_ok(httpd_req_t *req);
