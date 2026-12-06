// Replays recorded and synthetic warm-ups through warmup::Tracker.
// Build and run on a computer:  g++ -std=c++17 -I timer-p4/src test/warmup_test.cpp -o /tmp/warmup_test && /tmp/warmup_test
#include <cstdio>
#include <vector>
#include "warmup.h"
#include "fixtures.h"

static int failures = 0;

// replays a curve second by second, returns the second the warm-up ended or -1
template <size_t N>
int replay(const Point (&curve)[N], int brewMin = 93, int brewMax = 94, int seconds = 7200) {
  warmup::Tracker tracker;
  size_t next = 0;
  int temp = curve[0].temp;
  for (int t = curve[0].t; t <= seconds; t++) {
    while (next < N && curve[next].t <= t) temp = curve[next++].temp;
    if (tracker.update(temp, brewMin, brewMax + 1, (unsigned long)t * 1000)) return t;
  }
  return -1;
}

static void expect(const char *name, int got, int want) {
  bool ok = got == want;
  if (!ok) failures++;
  printf("%-4s %-58s got %5d s  want %5d s\n", ok ? "ok" : "FAIL", name, got, want);
}

int main() {
  // recorded: the old firmware ended these at 1825 s, 3637 s and 180 s
  expect("normal cold start, peak 99 (2026-11-27)", replay(normal_2026_11_27), 1840);
  expect("peak only 98, old rule stuck for an hour (2026-11-30)", replay(stuck_2026_11_30), 1897);
  expect("ESP restart mid-warm-up, no peak, 5 min fallback (2026-11-25)", replay(partly_warm_2026_11_25), 390);

  // a brew range of 93-96 makes the band 93-97, which contains the peak: only time after the peak may count
  expect("wide band 93-97: rise through the band does not count", replay(normal_2026_11_27, 93, 96), 1600);

  // peak, then in the band from 100 s; a 5 s dip to 92 is within the grace, a 30 s dip restarts the settle time
  const Point shortDip[] = {{0, 99}, {100, 94}, {150, 92}, {155, 94}};
  expect("5 s dip below the band is ignored", replay(shortDip), 220);
  const Point longDip[] = {{0, 99}, {100, 94}, {150, 92}, {180, 94}};
  expect("30 s dip below the band restarts the settle time", replay(longDip), 300);

  const Point belowBand[] = {{0, 20}, {600, 92}};
  expect("stuck below the band never ends", replay(belowBand), -1);

  printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
  return failures ? 1 : 0;
}
