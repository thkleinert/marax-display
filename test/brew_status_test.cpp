// Ready, or not yet: the brew range and the optional steam minimum.
//   g++ -std=c++17 -I timer-p4/src test/brew_status_test.cpp -o /tmp/brew_status_test && /tmp/brew_status_test
#include <cstdio>

#include "brew_status.h"

using namespace brew_status;

static int failures = 0;

static void expect(const char *name, Status got, Status want) {
  static const char *names[] = {"HEATING", "SETTLING", "FLUSH_FIRST", "READY"};
  bool ok = got == want;
  if (!ok) failures++;
  printf("%-4s %-52s got %-12s want %s\n", ok ? "ok" : "FAIL", name, names[got], names[want]);
}

int main() {
  // steam minimum off: the brew range alone, as before
  expect("in range, steady", decide(93, false, 93, 94, 100, 0), READY);
  expect("top of the range", decide(94, false, 93, 94, 100, 0), READY);
  expect("below the range", decide(92, false, 93, 94, 124, 0), HEATING);
  expect("in range but rising", decide(93, true, 93, 94, 124, 0), HEATING);
  expect("above the range", decide(96, false, 93, 94, 124, 0), SETTLING);
  expect("off ignores a cold steam boiler", decide(93, false, 93, 94, 20, 0), READY);

  // steam minimum set
  expect("steam below the minimum", decide(93, false, 93, 94, 112, 120), FLUSH_FIRST);
  expect("steam at the minimum", decide(93, false, 93, 94, 120, 120), READY);
  expect("steam above the minimum", decide(93, false, 93, 94, 125, 120), READY);
  expect("heating comes first", decide(91, false, 93, 94, 112, 120), HEATING);
  expect("rising comes first", decide(93, true, 93, 94, 112, 120), HEATING);
  expect("settling comes first", decide(96, false, 93, 94, 112, 120), SETTLING);

  printf("\n%s\n", failures ? "FAILED" : "all passed");
  return failures ? 1 : 0;
}
