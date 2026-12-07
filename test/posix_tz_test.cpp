// The time zone check for the web page's setting.
//   g++ -std=c++17 -I timer-p4/src test/posix_tz_test.cpp timer-p4/src/posix_tz.c -o /tmp/posix_tz_test && /tmp/posix_tz_test

#include <cstdio>

#include "posix_tz.h"

static int failures;

static void expect(const char *tz, bool valid) {
  if (posix_tz_valid(tz) != valid) {
    std::printf("FAIL: \"%s\" should be %s\n", tz ? tz : "(null)", valid ? "valid" : "invalid");
    failures++;
  }
}

int main() {
  // the default and real zones
  expect("CET-1CEST,M3.5.0,M10.5.0/3", true);
  expect("GMT0BST,M3.5.0/1,M10.5.0", true);
  expect("EST5EDT,M3.2.0,M11.1.0", true);
  expect("PST8PDT,M3.2.0/2:00:00,M11.1.0/2:00:00", true);
  expect("UTC0", true);
  expect("JST-9", true);
  expect("IST-5:30", true);
  expect("<+0530>-5:30", true);
  expect("<-03>3", true);
  expect("AEST-10AEDT,M10.1.0,M4.1.0/3", true);
  expect("NZST-12NZDT,M9.5.0,M4.1.0/3", true);
  expect("EST5EDT", true);           // the rules are optional
  expect("CET-1CEST-2,J60,J300", true);
  expect("CET-1CEST,59,300/26", true); // zero-based days, a time past midnight
  expect("<+00>0<+02>-2,M3.5.0/1,M10.5.0/2", true);
  expect("ABCDEFGHIJ0", true); // the longest name
  expect("XXX-0:00:00", true);

  // broken ones the C library would take as UTC without a word
  expect(nullptr, false);
  expect("", false);
  expect("Europe/Berlin", false); // an Olson name, not POSIX
  expect("CET", false);           // no offset
  expect("CE-1", false);          // name too short
  expect("<+05>", false);
  expect("<+5>-5", false);
  expect("<+0530-5:30", false);
  expect("CET-25", false);
  expect("CET-1:60", false);
  expect("CET-1CEST,M13.5.0,M10.5.0/3", false);
  expect("CET-1CEST,M3.6.0,M10.5.0/3", false);
  expect("CET-1CEST,M3.5.7,M10.5.0/3", false);
  expect("CET-1CEST,M3.5.0", false);       // one rule only
  expect("CET-1CEST,M3.5.0,M10.5.0/168", false);
  expect("CET-1CEST,J0,J365", false);
  expect("CET-1CEST,M3.5.0,M10.5.0/3,", false);
  expect("CET-1 CEST", false);
  expect("ABCDEFGHIJK0", false);              // name too long for the C library
  expect("CET-1CEST,M3.5.0/-2,M10.5.0", false); // the C library reads no sign there
  expect("CET-1CEST,M3.5.0,M10.5.0/3\"", false);
  expect("ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKL0", false); // 64 characters

  if (failures) {
    std::printf("%d failure(s)\n", failures);
    return 1;
  }
  std::printf("posix_tz: all passed\n");
  return 0;
}
