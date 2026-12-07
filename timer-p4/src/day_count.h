// When today's shot count starts again: the local date as a day number, and whether a new
// date starts a new day. Plain C++, no ESP-IDF, so it can be tested on a computer, see
// test/day_count_test.cpp.
#pragma once

#include <stdint.h>

namespace day_count {

// days a date may move back and keep the count: a time zone change on the web page moves
// the local date by at most two (UTC-12 to UTC+14 is 26 hours)
const int32_t KEEP_BACK_DAYS = 2;

// days since 1970-01-01 of a yyyymmdd date (proleptic Gregorian, negative before 1970)
inline int32_t day_number(int32_t yyyymmdd) {
  int32_t y = yyyymmdd / 10000, m = yyyymmdd / 100 % 100, d = yyyymmdd % 100;
  y -= m <= 2; // the year starts in March, so the leap day comes last
  int32_t era = (y >= 0 ? y : y - 399) / 400;
  int32_t yoe = y - era * 400;                                   // [0, 399]
  int32_t doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1; // [0, 365]
  int32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;           // [0, 146096]
  return era * 146097 + doe - 719468;
}

// whether the count for the day `today` (yyyymmdd, 0 while unknown) starts again at `date`
// (yyyymmdd, never 0): when the date moves forward, or back by more than KEEP_BACK_DAYS, which
// no time zone change explains, so the count's date was wrong (a clock once set far ahead
// would otherwise hold the count until that date). Back by up to KEEP_BACK_DAYS keeps the
// count and its date: it's still that day's, and it rolls when the date passes it.
inline bool new_day(int32_t today, int32_t date) {
  if (today == 0 || date == today) return false;
  int32_t back = day_number(today) - day_number(date);
  return back < 0 || back > KEEP_BACK_DAYS;
}

} // namespace day_count
