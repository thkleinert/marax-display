// Checks a POSIX time zone string (the TZ variable) before the display takes it from the
// web page: "CET-1CEST,M3.5.0,M10.5.0/3", "UTC0", "<+0530>-5:30". The C library would
// take a broken one silently as UTC. Plain C, tested on a PC: test/posix_tz_test.cpp.
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define POSIX_TZ_MAX 63 // characters

/**
 * Whether text is a time zone the C library reads: a name of 3-10 letters (or <...> with
 * letters, digits, + and -) and its offset, optionally a summer time name with its offset
 * and the two rules when it starts and ends (Mm.w.d, Jn or n, each with /time).
 */
bool posix_tz_valid(const char *text);

#ifdef __cplusplus
}
#endif
