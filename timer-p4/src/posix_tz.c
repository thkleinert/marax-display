#include "posix_tz.h"

#include <ctype.h>
#include <string.h>

/** A number of 1 to max_digits digits, from min to max; advances p. */
static bool number(const char **p, int max_digits, long min, long max, long *value) {
  long v = 0;
  int digits = 0;
  while (isdigit((unsigned char)**p) && digits < max_digits) {
    v = v * 10 + (**p - '0');
    (*p)++;
    digits++;
  }
  if (digits == 0 || isdigit((unsigned char)**p) || v < min || v > max) return false;
  if (value) *value = v;
  return true;
}

// as the C library's tzset (newlib's, in picolibc) reads them
#define NAME_MIN 3
#define NAME_MAX 10

/** std or dst: 3-10 letters, or <...> of 3-10 letters, digits, + and -. */
static bool name(const char **p) {
  const char *s = *p;
  int n = 0;
  if (*s == '<') {
    s++;
    while (isalnum((unsigned char)s[n]) || s[n] == '+' || s[n] == '-') n++;
    if (n < NAME_MIN || n > NAME_MAX || s[n] != '>') return false;
    *p = s + n + 1;
    return true;
  }
  while (isalpha((unsigned char)s[n])) n++;
  if (n < NAME_MIN || n > NAME_MAX) return false;
  *p = s + n;
  return true;
}

/** [+-]hh[:mm[:ss]], hours up to max_hours; a rule's time has no sign. */
static bool offset(const char **p, long max_hours, bool sign) {
  if (sign && (**p == '+' || **p == '-')) (*p)++;
  if (!number(p, 3, 0, max_hours, NULL)) return false;
  for (int i = 0; i < 2 && **p == ':'; i++) {
    (*p)++;
    if (!number(p, 2, 0, 59, NULL)) return false;
  }
  return true;
}

/** When summer time starts or ends: Mm.w.d, Jn or n, optionally /time. */
static bool rule(const char **p) {
  if (**p == 'M') {
    (*p)++;
    if (!number(p, 2, 1, 12, NULL) || *(*p)++ != '.') return false;
    if (!number(p, 1, 1, 5, NULL) || *(*p)++ != '.') return false;
    if (!number(p, 1, 0, 6, NULL)) return false;
  } else if (**p == 'J') {
    (*p)++;
    if (!number(p, 3, 1, 365, NULL)) return false;
  } else if (!number(p, 3, 0, 365, NULL)) {
    return false;
  }
  if (**p == '/') {
    (*p)++;
    return offset(p, 167, false);
  }
  return true;
}

bool posix_tz_valid(const char *text) {
  if (!text || strlen(text) > POSIX_TZ_MAX) return false;
  const char *p = text;
  if (!name(&p) || !offset(&p, 24, true)) return false;
  if (*p == '\0') return true;
  if (!name(&p)) return false;
  if (*p != ',' && *p != '\0' && !offset(&p, 24, true)) return false;
  if (*p == '\0') return true;
  if (*p++ != ',' || !rule(&p) || *p++ != ',' || !rule(&p)) return false;
  return *p == '\0';
}
