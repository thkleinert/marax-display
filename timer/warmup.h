// Detects the end of the warm-up after switching on. Kept free of Arduino code so it can be
// tested on a computer, see test/warmup_test.cpp.
//
// After switching on, the hx temperature rises, overshoots and falls back into the brew range.
// The warm-up is over once the temperature has stayed in the band for SETTLE_AFTER_PEAK after
// overshooting to PEAK_TEMP, or for SETTLE_NO_PEAK if it never overshoots (e.g. when the machine
// was switched on while still warm, or the ESP restarted during a warm-up). Waiting for the
// overshoot to reach a fixed temperature before declaring the end, as earlier versions did with
// 99 °C, got stuck whenever the overshoot fell a degree short - normal peaks are 99-102 °C, and
// on 2026-11-30 it peaked at 98 °C and showed HEATING at 93-94 °C for half an hour.
#pragma once

namespace warmup {

const int PEAK_TEMP = 97;                         // °C, the overshoot after switching on reaches at least this
const unsigned long SETTLE_AFTER_PEAK = 120000UL; // ms in the band after the peak
const unsigned long SETTLE_NO_PEAK = 300000UL;    // ms in the band without a peak; a cold start passes through the
                                                  // band on its way up in at most ~90 s, so this never ends it early
const unsigned long BAND_GRACE = 10000UL;         // ms outside the band that don't restart the settle time

struct Tracker {
  bool peaked = false;
  bool inBand = false;         // in the band, or outside it for less than BAND_GRACE
  bool outside = false;        // currently outside the band
  unsigned long bandSince = 0; // start of the time in the band that counts
  unsigned long outSince = 0;  // start of the current excursion outside the band

  void reset() { *this = Tracker(); }

  // feed the current hx temperature, returns true once the warm-up is over
  bool update(int hx, int bandMin, int bandMax, unsigned long now) {
    if (!peaked && hx >= PEAK_TEMP) {
      peaked = true;
      bandSince = now; // with a wide band the peak can be inside it; only time after the peak counts
    }
    if (hx >= bandMin && hx <= bandMax) {
      outside = false;
      if (!inBand) {
        inBand = true;
        bandSince = now;
      }
    } else if (inBand) {
      if (!outside) {
        outside = true;
        outSince = now;
      }
      if (now - outSince > BAND_GRACE) {
        inBand = false;
      }
    }
    unsigned long settle = peaked ? SETTLE_AFTER_PEAK : SETTLE_NO_PEAK;
    return inBand && !outside && now - bandSince >= settle;
  }
};

} // namespace warmup
