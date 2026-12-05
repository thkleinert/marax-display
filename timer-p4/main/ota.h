// Updates over WiFi: POST a new build to http://marax-display.local/ota with the
// password from secrets.h (tools/ota-p4.sh does it). A new build that doesn't reach the
// network within OTA_CONFIRM_SECONDS restarts, and the board goes back to the old one.
#pragma once

#define OTA_CONFIRM_SECONDS 90

/** Starts the web server: the timer page (web.cpp), GET /diag for the wiring and sync, POST /ota for an update. */
void ota_start(void);
