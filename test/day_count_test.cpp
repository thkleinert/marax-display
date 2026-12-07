// When today's shot count starts again.
//   g++ -std=c++17 -I timer-p4/src test/day_count_test.cpp -o /tmp/day_count_test && /tmp/day_count_test
#include <cstdio>

#include "day_count.h"

using namespace day_count;

static int failures = 0;

static void expect(const char *name, long got, long want) {
  bool ok = got == want;
  if (!ok) failures++;
  printf("%-4s %-52s got %-8ld want %ld\n", ok ? "ok" : "FAIL", name, got, want);
}

int main() {
  // day numbers
  expect("1970-01-01 is day 0", day_number(19700101), 0);
  expect("2000-03-01", day_number(20000301), 11017);
  expect("2026-12-07", day_number(20261207), 20794);
  expect("across a month end", day_number(20260301) - day_number(20260228), 1);
  expect("across a year end", day_number(20270101) - day_number(20261231), 1);
  expect("a leap day", day_number(20280229) - day_number(20280228), 1);
  expect("after a leap day", day_number(20280301) - day_number(20280229), 1);
  expect("no leap day in 2100", day_number(21000301) - day_number(21000228), 1);
  expect("a leap day in 2000", day_number(20000301) - day_number(20000228), 2);
  expect("a leap year has 366 days", day_number(20290101) - day_number(20280101), 366);
  expect("a year has 365 days", day_number(20270101) - day_number(20260101), 365);

  // the rule
  expect("forward 1 day is a new day", new_day(20261207, 20261208), true);
  expect("forward a year is a new day", new_day(20261207, 20271207), true);
  expect("the same day keeps the count", new_day(20261207, 20261207), false);
  expect("back 1 day keeps the count", new_day(20261207, 20261206), false);
  expect("back 2 days keeps the count", new_day(20261207, 20261205), false);
  expect("back 3 days is a new day", new_day(20261207, 20261204), true);
  expect("back years is a new day", new_day(20300101, 20261207), true);
  expect("forward across a month end", new_day(20260228, 20260301), true);
  expect("forward across a year end", new_day(20261231, 20270101), true);
  expect("forward onto a leap day", new_day(20280228, 20280229), true);
  expect("back 1 across a year end keeps", new_day(20270101, 20261231), false);
  expect("back 2 across a month end keeps", new_day(20260301, 20260227), false);
  expect("back 3 across a month end is new", new_day(20260301, 20260226), true);
  expect("back 2 across a leap day keeps", new_day(20280301, 20280228), false);
  expect("back 3 across a leap day is new", new_day(20280301, 20280227), true);
  expect("an unknown count date isn't a new day", new_day(0, 20261207), false);

  printf("\n%s\n", failures ? "FAILED" : "all passed");
  return failures ? 1 : 0;
}
