// Whether the machine is ready for a shot once it has warmed up: the coffee temperature
// against the brew range and, when set, the steam boiler against the steam minimum. Plain
// C++, no ESP-IDF, so it can be tested on a computer, see test/brew_status_test.cpp.
#pragma once

namespace brew_status {

enum Status {
  HEATING,     // below the brew range, or still rising
  SETTLING,    // above it
  FLUSH_FIRST, // coffee ready, but the steam boiler is below the steam minimum
  READY,
};

// hx, steam: °C as the machine reports them; rising: the coffee temperature still climbs
// (or its trend is still unknown); steam_min: 0 for off
inline Status decide(int hx, bool rising, int brew_min, int brew_max, int steam, int steam_min) {
  if (hx < brew_min || rising) return HEATING;
  if (hx > brew_max) return SETTLING;
  if (steam_min > 0 && steam < steam_min) return FLUSH_FIRST;
  return READY;
}

} // namespace brew_status
