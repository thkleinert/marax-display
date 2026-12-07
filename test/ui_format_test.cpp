// Checks the number, time and date formatting of the P4 display's screens.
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

  // the shots widget
  ui_format_ago(s, sizeof(s), 0);
  expect("ago: just pulled", s, "just now");
  ui_format_ago(s, sizeof(s), 59);
  expect("ago: under a minute", s, "just now");
  ui_format_ago(s, sizeof(s), 60);
  expect("ago: a minute", s, "1 min ago");
  ui_format_ago(s, sizeof(s), 12 * 60 + 59);
  expect("ago: minutes round down", s, "12 min ago");
  ui_format_ago(s, sizeof(s), 3599);
  expect("ago: just under an hour", s, "59 min ago");
  ui_format_ago(s, sizeof(s), 3600);
  expect("ago: an hour", s, "1 h ago");
  ui_format_ago(s, sizeof(s), 47 * 3600 + 3599);
  expect("ago: hours up to two days", s, "47 h ago");
  ui_format_ago(s, sizeof(s), 3 * 86400 + 5);
  expect("ago: days", s, "3 days ago");

  const uint8_t shots[] = {29, 27, 31, 28, 26, 28};
  ui_format_average(s, sizeof(s), shots, 6);
  expect("average of six", s, "28.2 s");
  ui_format_average(s, sizeof(s), shots, 2);
  expect("average, whole", s, "28.0 s");
  const uint8_t thirds[] = {28, 28, 29};
  ui_format_average(s, sizeof(s), thirds, 3);
  expect("average rounds to tenths", s, "28.3 s");
  const uint8_t half[] = {27, 28, 28, 28};
  ui_format_average(s, sizeof(s), half, 4);
  expect("average rounds half up", s, "27.8 s");
  const uint8_t long_ones[] = {255, 255, 255, 255, 255, 255, 255, 255};
  ui_format_average(s, sizeof(s), long_ones, 8);
  expect("average of the longest", s, "255.0 s");
  ui_format_average(s, sizeof(s), shots, 0);
  expect("average without shots", s, "--");

  // the clock widget
  ui_format_time(s, sizeof(s), 7, 42);
  expect("time with leading zero", s, "07:42");
  ui_format_time(s, sizeof(s), 23, 5);
  expect("time late", s, "23:05");
  ui_format_time(s, sizeof(s), -1, 0);
  expect("time unknown", s, "--:--");
  expect("weekday Sunday", ui_format_weekday(0), "Sunday");
  expect("weekday Monday", ui_format_weekday(1), "Monday");
  expect("weekday Saturday", ui_format_weekday(6), "Saturday");
  expect("weekday out of range", ui_format_weekday(7), "");
  ui_format_date(s, sizeof(s), 7, 12, 2026);
  expect("date", s, "7 December 2026");
  ui_format_date(s, sizeof(s), 1, 1, 2027);
  expect("date in January", s, "1 January 2027");
  ui_format_date(s, sizeof(s), 30, 9, 2026);
  expect("longest month", s, "30 September 2026");
  ui_format_date(s, sizeof(s), 1, 13, 2026);
  expect("month out of range", s, "");
  ui_format_date(s, sizeof(s), 1, 0, 2026);
  expect("month zero", s, "");

  printf("\n%s\n", failures ? "FAILED" : "all passed");
  return failures ? 1 : 0;
}
