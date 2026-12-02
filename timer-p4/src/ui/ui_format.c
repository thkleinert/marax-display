#include "ui_format.h"

#include <stdio.h>

// tenths of a gram, rounded half away from zero, so 18.25 shows as 18.3 like in Open Beans
static long tenths(float grams) {
  return (long)(grams * 10.0f + (grams < 0 ? -0.5f : 0.5f));
}

void ui_format_decimal(char *out, size_t size, float value) {
  long t = tenths(value);
  long whole = t / 10, frac = t % 10;
  if (frac < 0) frac = -frac;
  snprintf(out, size, "%s%ld.%ld", t < 0 && whole == 0 ? "-" : "", whole, frac);
}

void ui_format_dose(char *out, size_t size, float grams) {
  char number[24];
  ui_format_decimal(number, sizeof(number), grams);
  snprintf(out, size, "%s g", number);
}

void ui_format_yield(char *out, size_t size, float grams) {
  long t = tenths(grams);
  if (t % 10 == 0) {
    snprintf(out, size, "%ld g", t / 10);
  } else {
    ui_format_dose(out, size, grams);
  }
}

void ui_format_duration(char *out, size_t size, int seconds) {
  if (seconds < 100) {
    snprintf(out, size, "%d s", seconds);
  } else {
    snprintf(out, size, "%d:%02d", seconds / 60, seconds % 60);
  }
}

void ui_format_upper(char *out, size_t size, const char *text) {
  if (size == 0) return;
  size_t pos = 0;
  for (const unsigned char *p = (const unsigned char *)text; *p && pos + 1 < size; p++) {
    unsigned char c = *p;
    if (c >= 'a' && c <= 'z') {
      c = (unsigned char)(c - 'a' + 'A');
    } else if (c == 0xC3 && p[1] >= 0xA0 && p[1] <= 0xBE && p[1] != 0xB7) {
      // UTF-8 of à…þ (U+00E0…U+00FE except ÷) to À…Þ, the same lead byte
      if (pos + 2 >= size) break;
      out[pos++] = (char)c;
      out[pos++] = (char)(*++p - 0x20);
      continue;
    }
    out[pos++] = (char)c;
  }
  out[pos] = '\0';
}

void ui_format_count(char *out, size_t size, uint32_t count) {
  char digits[16];
  int n = snprintf(digits, sizeof(digits), "%lu", (unsigned long)count);
  size_t pos = 0;
  for (int i = 0; i < n && pos + 4 < size; i++) {
    if (i > 0 && (n - i) % 3 == 0) {
      // U+2009 thin space, keeps the groups together without a comma or dot
      out[pos++] = (char)0xE2;
      out[pos++] = (char)0x80;
      out[pos++] = (char)0x89;
    }
    out[pos++] = digits[i];
  }
  if (size > 0) out[pos < size ? pos : size - 1] = '\0';
}
