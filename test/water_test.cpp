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
    // recorded 2026-12-13: at rest, steam around its target, the heater cycling; the heater
    // off with steam 1 or more under the target for 7 s at most
    water::Watch w;
    expect("idle at the target, heater off", replay(w, {112, 112, false}, 60, t), false);
    expect("3 under the target, heater off, 7 s", replay(w, {109, 112, false}, 7, t), false);
    expect("then the heater comes on", replay(w, {109, 112, true}, 2, t), false);
    expect("1 under, heater off, 7 s again", replay(w, {111, 112, false}, 7, t), false);
  }
  {
    // after a flush the target jumped to 136 and the heater came on at once
    water::Watch w;
    expect("flush: far under the target, heating", replay(w, {113, 136, true}, 60, t), false);
  }
  {
    // switched on cold with the tank empty: the heater never comes on
    water::Watch w;
    expect("cold, heater off, 19 s", replay(w, {25, 124, false}, 19, t), false);
    expect("cold, heater off, 21 s", replay(w, {25, 124, false}, 2, t), true);
    expect("still empty a minute later", replay(w, {25, 124, false}, 60, t), true);
    expect("tank refilled: the heater comes on", replay(w, {25, 124, true}, 1, t), false);
  }
  {
    // the tank runs dry at rest (recorded 2026-12-19): steam 2 under its target, heater off
    water::Watch w;
    expect("at rest, 2 under the target, heater off, 19 s", replay(w, {110, 112, false}, 19, t), false);
    expect("at rest, 2 under the target, heater off, 21 s", replay(w, {110, 112, false}, 2, t), true);
    expect("the tank back: the target jumps, the heater comes on", replay(w, {107, 124, true}, 1, t), false);
    expect("warm, 6 under the target, heater off, 25 s", replay(w, {118, 124, false}, 25, t), true);
    expect("a heater pause doesn't count: on for a second", replay(w, {118, 124, true}, 1, t), false);
    expect("then off again for 15 s", replay(w, {118, 124, false}, 15, t), false);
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
