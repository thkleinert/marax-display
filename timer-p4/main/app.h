// What the screens show and what a tap does: the open bags and recipes from Open Beans,
// the bean picked (kept across restarts), the machine's temperatures and the clock.
// The rest of the machine state is still sample data until the warm-up and shot logic
// from ../timer is ported.
#pragma once

/** Shows the first screen and hooks up the taps. Call with the display locked. */
void app_start(void);

/** Starts the clock (SNTP) and Open Beans. Call once the network stack is up. */
void app_start_network(void);
