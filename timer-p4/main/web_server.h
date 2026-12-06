// The timer's web page and its API on the display's web server, see web.cpp.
#pragma once

#include "esp_http_server.h"

#ifdef __cplusplus
extern "C" {
#endif

void web_register(httpd_handle_t server);

#ifdef __cplusplus
}
#endif
