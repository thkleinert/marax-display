// Number formatting for the screens. Plain C without LVGL, so it's tested on the host.
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** A number with one decimal, rounded half away from zero: "18.0", "18.3". */
void ui_format_decimal(char *out, size_t size, float value);

/** A value with as many decimals as its step needs: 12 / 12.5 / 12.25 for steps 1 / 0.5 / 0.25. */
void ui_format_step(char *out, size_t size, float value, float step);

/** Grams with one decimal: "18.0 g". */
void ui_format_dose(char *out, size_t size, float grams);

/** Grams, the decimal only when there is one: "36 g", "36.5 g". */
void ui_format_yield(char *out, size_t size, float grams);

/** Seconds, as minutes from 100 s on: "28 s", "3:00". */
void ui_format_duration(char *out, size_t size, int seconds);

/** Thousands separated by a thin space: "5 437". */
void ui_format_count(char *out, size_t size, uint32_t count);

/** Upper case for captions, Latin-1 letters included: "Rösterei" → "RÖSTEREI". ß stays. */
void ui_format_upper(char *out, size_t size, const char *text);

/** How long ago, for the shots widget: "just now", "12 min ago", "3 h ago", "2 days ago". */
void ui_format_ago(char *out, size_t size, int32_t seconds);

/** The mean of shot times with one decimal, "27.4 s"; "--" for none. */
void ui_format_average(char *out, size_t size, const uint8_t *seconds, int count);

/** The clock, "07:42"; "--:--" while the time isn't known (hour < 0). */
void ui_format_time(char *out, size_t size, int hour, int minute);

/** The weekday, 0 = Sunday: "Monday"; "" out of range. */
const char *ui_format_weekday(int weekday);

/** A date in words: "7 December 2026"; "" for a month out of range. */
void ui_format_date(char *out, size_t size, int day, int month, int year);

#ifdef __cplusplus
}
#endif
