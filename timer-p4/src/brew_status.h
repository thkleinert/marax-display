// Whether the machine is ready for a shot once it has warmed up: the coffee temperature
// against the brew range and, when set, the steam boiler against the steam minimum. Plain
// C++, no ESP-IDF, so it can be tested on a computer, see test/brew_status_test.cpp.
#pragma once

namespace brew_status {

enum Status {
  SETTLING,    // outside the brew range, or still rising
  FLUSH_FIRST, // coffee ready, but the steam boiler is below the steam minimum
  READY,
};

// hx, steam: °C as the machine reports them; rising: the coffee temperature still climbs
// (or its trend is still unknown); steam_min: 0 for off. Once warmed up, the machine is
// hot: anything off the range is the heat exchanger finding back after a shot, a flush or
// a refill, overshooting above the range and dipping below it, so that's SETTLING, both
// ways. HEATING belongs to the warm-up alone, which the caller decides.
inline Status decide(int hx, bool rising, int brew_min, int brew_max, int steam, int steam_min) {
  if (hx < brew_min || hx > brew_max || rising) return SETTLING;
  if (steam_min > 0 && steam < steam_min) return FLUSH_FIRST;
  return READY;
}

} // namespace brew_status
