// WiFi through the ESP32-C6, and the display's name on the network.
#pragma once

#include <stdbool.h>

// reachable as http://marax-display.local
#define NET_HOSTNAME "marax-display"

/** Connects with the credentials from secrets.h and keeps reconnecting. */
void net_start(void);

/** Whether the display has an address on the network. */
bool net_connected(void);
