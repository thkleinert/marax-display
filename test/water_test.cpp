// The empty water tank: the heater staying off while steam is well below its target.
//   g++ -std=c++17 -I timer-p4/src test/water_test.cpp -o /tmp/water_test && /tmp/water_test
#include <cstdio>

#include "water.h"

static int failures = 0;

static void expect(const char *name, bool got, bool want) {
  bool ok = got == want;
  if (!ok) failures++;
  printf("%-4s %-60s got %-5s want %s\n", ok ? "ok" : "FAIL", name, got ? "empty" : "fine", want ? "empty" : "fine");
}

struct Reading {
  int steam, target;
  bool heating;
};

// one reading a second, like the machine; returns the last answer
static bool replay(water::Watch &w, Reading r, int seconds, unsigned long &t) {
  bool empty = false;
  for (int i = 0; i < seconds; i++, t += 1000) empty = w.update(r.steam, r.target, r.heating, t);
  return empty;
}

int main() {
  unsigned long t = 1000;
  {
    // recorded 2026-12-13: idle, steam around its target, the heater cycling
    water::Watch w;
    expect("idle at the target, heater off", replay(w, {113, 112, false}, 60, t), false);
    expect("2 degrees under the target, heater off", replay(w, {110, 112, false}, 60, t), false);
  }
  {
    // after a flush the target jumped to 136 and the heater came on at once
    water::Watch w;
    expect("flush: far under the target, heating", replay(w, {113, 136, true}, 60, t), false);
  }
  {
    // switched on cold with the tank empty: the heater never comes on
    water::Watch w;
    expect("cold, heater off, 14 s", replay(w, {25, 124, false}, 14, t), false);
    expect("cold, heater off, 16 s", replay(w, {25, 124, false}, 2, t), true);
    expect("still empty a minute later", replay(w, {25, 124, false}, 60, t), true);
    expect("tank refilled: the heater comes on", replay(w, {25, 124, true}, 1, t), false);
  }
  {
    // the tank runs dry while warm: steam falls under its target, the heater stays off
    water::Watch w;
    expect("warm, 3 under the target, heater off, 10 s", replay(w, {121, 124, false}, 10, t), false);
    expect("warm, 3 under the target, heater off, 20 s", replay(w, {120, 124, false}, 10, t), true);
    expect("a heater pause doesn't count: on for a second", replay(w, {120, 124, true}, 1, t), false);
    expect("then off again for 10 s", replay(w, {120, 124, false}, 10, t), false);
  }
  {
    // the first lines after switching on may carry no target yet
    water::Watch w;
    expect("no target yet", replay(w, {25, 0, false}, 60, t), false);
  }
  {
    // no data: start over
    water::Watch w;
    replay(w, {25, 124, false}, 20, t);
    w.reset();
    expect("after a reset, 5 s", replay(w, {25, 124, false}, 5, t), false);
  }

  printf("\n%s\n", failures ? "FAILED" : "all passed");
  return failures ? 1 : 0;
}
