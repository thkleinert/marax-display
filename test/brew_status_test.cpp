// Ready, or not yet: the brew range and the optional steam minimum.
//   g++ -std=c++17 -I timer-p4/src test/brew_status_test.cpp -o /tmp/brew_status_test && /tmp/brew_status_test
#include <cstdio>

#include "brew_status.h"

using namespace brew_status;

static int failures = 0;

static void expect(const char *name, Status got, Status want) {
  static const char *names[] = {"SETTLING", "FLUSH_FIRST", "READY", "PREPARING"};
  bool ok = got == want;
  if (!ok) failures++;
  printf("%-4s %-52s got %-12s want %s\n", ok ? "ok" : "FAIL", name, names[got], names[want]);
}

int main() {
  // steam minimum off: the brew range alone
  expect("in range, steady", decide(93, false, false, false, false, 93, 94, 100, 0), READY);
  expect("top of the range", decide(94, false, false, false, false, 93, 94, 100, 0), READY);
  expect("off ignores a cold steam boiler", decide(93, false, false, false, false, 93, 94, 20, 0), READY);

  // once warm, off the range is settling both ways, never heating
  expect("above the range", decide(96, false, false, false, false, 93, 94, 124, 0), SETTLING);
  expect("above the range and rising", decide(97, true, false, false, false, 93, 94, 124, 0), SETTLING);
  expect("dipped below the range", decide(91, false, false, false, false, 93, 94, 124, 0), SETTLING);
  expect("in range but rising", decide(93, true, false, false, false, 93, 94, 124, 0), SETTLING);

  // steam minimum set
  expect("steam below the minimum", decide(93, false, false, false, false, 93, 94, 112, 120), FLUSH_FIRST);
  expect("steam at the minimum", decide(93, false, false, false, false, 93, 94, 120, 120), READY);
  expect("steam above the minimum", decide(93, false, false, false, false, 93, 94, 125, 120), READY);
  expect("below the range comes first", decide(91, false, false, false, false, 93, 94, 112, 120), SETTLING);
  expect("rising comes first", decide(93, true, false, false, false, 93, 94, 112, 120), SETTLING);
  expect("above the range comes first", decide(96, false, false, false, false, 93, 94, 112, 120), SETTLING);

  // once ready, a slow climb within the range stays ready (2026-12-13: 92 to 94 within a
  // minute flickered READY, SETTLING, READY); getting ready still needs the climb to end
  expect("ready, still climbing within the range", decide(94, true, true, false, false, 93, 94, 125, 120), READY);
  expect("ready, but left the range", decide(95, true, true, false, false, 93, 94, 125, 120), SETTLING);
  expect("not ready yet, climbing", decide(93, true, false, false, false, 93, 94, 125, 120), SETTLING);
  expect("flush first, still climbing within the range", decide(94, true, true, false, false, 93, 94, 112, 120),
         FLUSH_FIRST);

  // after a flush the steam boiler is on its way up: settling, not flush first
  // (2026-12-13: FLUSH FIRST stayed 25 s after the flush, steam reached 120 after 38 s)
  expect("flushed, steam still below the minimum", decide(93, false, true, true, false, 93, 94, 113, 120), SETTLING);
  expect("flushed, steam reached the minimum", decide(93, false, false, true, false, 93, 94, 122, 120), READY);
  expect("flushed, coffee still below the range", decide(92, false, false, true, false, 93, 94, 122, 120), SETTLING);
  expect("flushed, back in range but climbing", decide(93, true, false, true, false, 93, 94, 122, 120), SETTLING);
  expect("flushed, steam minimum off", decide(93, false, true, true, false, 93, 94, 100, 0), READY);

  // the flush FLUSH FIRST asked for: PREPARING until coffee and steam are both ready
  // (2026-12-13: coffee 93, then 92 for half a minute, steam 113 to 120 in 38 s)
  expect("preparing: coffee fine, steam on its way", decide(93, false, false, true, true, 93, 94, 113, 120),
         PREPARING);
  expect("preparing: steam there, coffee dipped", decide(92, false, false, true, true, 93, 94, 120, 120), PREPARING);
  expect("preparing: both there, coffee still climbing", decide(93, true, false, true, true, 93, 94, 122, 120),
         PREPARING);
  expect("preparing: both there", decide(93, false, false, true, true, 93, 94, 122, 120), READY);
  expect("preparing: coffee overshot above the range", decide(96, false, false, true, true, 93, 94, 122, 120),
         PREPARING);

  printf("\n%s\n", failures ? "FAILED" : "all passed");
  return failures ? 1 : 0;
}
