// Checks the number formatting of the P4 display's screens.
// Build and run on a computer:
//   g++ -std=c++17 -I timer-p4/src/ui test/ui_format_test.cpp timer-p4/src/ui/ui_format.c -o /tmp/ui_format_test && /tmp/ui_format_test
#include <cstdio>
#include <cstring>
#include "ui_format.h"

static int failures = 0;

static void expect(const char *name, const char *got, const char *want) {
  bool ok = strcmp(got, want) == 0;
  if (!ok) failures++;
  printf("%-4s %-40s got %-14s want %s\n", ok ? "ok" : "FAIL", name, got, want);
}

int main() {
  char s[32];

  ui_format_dose(s, sizeof(s), 18.0f);
  expect("dose with one decimal", s, "18.0 g");
  ui_format_dose(s, sizeof(s), 18.25f);
  expect("dose rounds half up", s, "18.3 g");
  ui_format_dose(s, sizeof(s), 9.04f);
  expect("dose rounds down", s, "9.0 g");

  ui_format_yield(s, sizeof(s), 36.0f);
  expect("whole yield without decimal", s, "36 g");
  ui_format_yield(s, sizeof(s), 40.5f);
  expect("yield with its decimal", s, "40.5 g");
  ui_format_yield(s, sizeof(s), 250.0f);
  expect("filter yield", s, "250 g");

  ui_format_duration(s, sizeof(s), 28);
  expect("shot time in seconds", s, "28 s");
  ui_format_duration(s, sizeof(s), 99);
  expect("seconds up to 99", s, "99 s");
  ui_format_duration(s, sizeof(s), 180);
  expect("filter time in minutes", s, "3:00");
  ui_format_duration(s, sizeof(s), 245);
  expect("minutes with seconds", s, "4:05");

  ui_format_count(s, sizeof(s), 5437);
  expect("thousands with thin space", s, "5\xE2\x80\x89" "437");
  ui_format_count(s, sizeof(s), 999);
  expect("below a thousand", s, "999");
  ui_format_count(s, sizeof(s), 1234567);
  expect("millions", s, "1\xE2\x80\x89" "234\xE2\x80\x89" "567");
  ui_format_count(s, 6, 5437);
  expect("count cut off within the buffer", s, "5\xE2\x80\x89" "4");

  ui_format_upper(s, sizeof(s), "Roastery A");
  expect("ASCII upper case", s, "ROASTERY A");
  ui_format_upper(s, sizeof(s), "R\xC3\xB6sterei \xC3\xBC" "ber");
  expect("umlauts upper case", s, "R\xC3\x96STEREI \xC3\x9C" "BER");
  ui_format_upper(s, sizeof(s), "Stra\xC3\x9F" "e");
  expect("sharp s stays", s, "STRA\xC3\x9F" "E");
  ui_format_upper(s, 3, "\xC3\xA4" "x");
  expect("multibyte letter not split", s, "\xC3\x84");

  ui_format_step(s, sizeof(s), 12, 1);
  expect("whole step, no decimals", s, "12");
  ui_format_step(s, sizeof(s), 12.5f, 0.5f);
  expect("half step, one decimal", s, "12.5");
  ui_format_step(s, sizeof(s), 12, 0.5f);
  expect("half step on a whole number", s, "12.0");
  ui_format_step(s, sizeof(s), 3.25f, 0.25f);
  expect("quarter step, two decimals", s, "3.25");
  ui_format_step(s, sizeof(s), 0.3f, 0.1f);
  expect("tenth step", s, "0.3");
  ui_format_step(s, sizeof(s), -0.01f, 0.1f);
  expect("no minus zero", s, "0.0");
  ui_format_step(s, sizeof(s), 12.5f, 0);
  expect("no step, the value's own decimal", s, "12.5");
  ui_format_step(s, sizeof(s), 12, 0);
  expect("no step, whole number", s, "12");

  ui_format_upper(s, 3, "x\xC3\x96");
  expect("upper-case umlaut not split", s, "X");
  ui_format_upper(s, 4, "x\xE2\x82\xAC");
  expect("three-byte character not split", s, "X");
  ui_format_upper(s, sizeof(s), "5 \xE2\x82\xAC caf\xC3\xA9");
  expect("euro kept, accent upper case", s, "5 \xE2\x82\xAC CAF\xC3\x89");

  printf("\n%s\n", failures ? "FAILED" : "all passed");
  return failures ? 1 : 0;
}
