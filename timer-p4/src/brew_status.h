// Whether the machine is ready for a shot once it has warmed up: the coffee temperature
// against the brew range and, when set, the steam boiler against the steam minimum. Plain
// C++, no ESP-IDF, so it can be tested on a computer, see test/brew_status_test.cpp.
#pragma once

namespace brew_status {

enum Status {
  SETTLING,    // outside the brew range, or still rising
  FLUSH_FIRST, // coffee ready, but the steam boiler is below the steam minimum
  READY,
  PREPARING,   // flushed at FLUSH_FIRST: until coffee and steam are both ready
};

// hx, steam: °C as the machine reports them; rising: the coffee temperature still climbs
// (or its trend is still unknown); steam_min: 0 for off. Once warmed up, the machine is
// hot: anything off the range is the heat exchanger finding back after a shot, a flush or
// a refill, overshooting above the range and dipping below it, so that's SETTLING, both
// ways. HEATING belongs to the warm-up alone, which the caller decides.
//
// was_ready: the last decision wasn't SETTLING. Rising only keeps the coffee from getting
// ready; once it is, a slow climb within the range (92, 93, 94 within a minute) doesn't
// send it back to SETTLING, only leaving the range does.
// flushed: the pump ran a moment ago (a flush, a shot, or a refill the display can't tell
// apart). The machine heats the steam boiler at once, so below the steam minimum that's
// SETTLING on its way up, not FLUSH_FIRST.
// preparing: the flush FLUSH_FIRST asked for: PREPARING until coffee and steam are both
// ready, whichever of them is still on its way.
inline Status decide(int hx, bool rising, bool was_ready, bool flushed, bool preparing, int brew_min, int brew_max,
                     int steam, int steam_min) {
  bool coffee_ready = hx >= brew_min && hx <= brew_max && !(rising && !was_ready);
  bool steam_ready = steam_min <= 0 || steam >= steam_min;
  if (preparing) return coffee_ready && steam_ready ? READY : PREPARING;
  if (!coffee_ready) return SETTLING;
  if (!steam_ready) return flushed ? SETTLING : FLUSH_FIRST;
  return READY;
}

} // namespace brew_status
