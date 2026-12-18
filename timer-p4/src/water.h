// Whether the water tank looks empty. The Mara X stops heating when the float in its tank
// reports low water, so the sign is the heater staying off while the steam boiler is well
// below its target: normally the heater comes on within a second of that. Plain C++, no
// ESP-IDF, so it can be tested on a computer, see test/water_test.cpp.
#pragma once

namespace water {

// °C steam must be below its target, and for how long with the heater off. Recorded
// 2026-12-13 with a full tank: the heater off with steam 3 °C under its target for 3 s at
// most (the target jumping between 112 and 126 in coffee mode), never 4 °C or more.
const int STEAM_GAP = 5;
const unsigned long EMPTY_AFTER_MS = 20000;

class Watch {
public:
  // One reading of the machine. Returns true while the tank looks empty; the heater coming
  // on, or steam back near its target, ends it at once. Not while the pump runs (reset()
  // instead): a boiler refill may hold the heater off.
  bool update(int steam, int steam_target, bool heating, unsigned long now_ms) {
    bool wanting = steam_target > 0 && steam <= steam_target - STEAM_GAP;
    if (heating || !wanting) {
      since_ = 0;
      empty_ = false;
      return false;
    }
    if (since_ == 0) since_ = now_ms ? now_ms : 1;
    if (now_ms - since_ >= EMPTY_AFTER_MS) empty_ = true;
    return empty_;
  }

  // no data from the machine, or the pump running: forget, so it starts over afterwards
  void reset() {
    since_ = 0;
    empty_ = false;
  }

  bool empty() const { return empty_; }

private:
  unsigned long since_ = 0; // since when the heater has stayed off while it shouldn't, 0: not
  bool empty_ = false;
};

} // namespace water
