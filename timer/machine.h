// Parses the machine's serial output. Kept free of Arduino code so it can be tested on a computer,
// see test/machine_test.cpp.
#pragma once
#include <stdio.h>
#include <string.h>

// latest data from the machine's serial output, e.g. "C1.06,116,124,093,0840,1,0"
struct MachineData {
  char mode;             // 'C' = coffee priority, 'V' = steam (vapour) priority
  int steamTemp;         // °C
  int targetSteamTemp;   // °C
  int hxTemp;            // heat exchanger temperature, °C
  int fastHeatCountdown; // s
  bool heating;          // heating element on
};

// the machine sends fixed-width, zero-padded fields, so a line that lost a byte (which SoftwareSerial can do while
// WiFi is busy, and the first line after a restart usually starts mid-line) has a field of the wrong width: "096"
// becomes "06", or the countdown "0840" moves into the hx field
inline bool hasExpectedFieldWidths(const char *line) {
  static const int widths[] = {3, 3, 3, 4, 1}; // steam, steam target, hx, fast-heat countdown, heating
  const int count = sizeof(widths) / sizeof(widths[0]);
  const char *p = strchr(line, ',');
  if (p == nullptr || p - line < 2) {
    return false;
  }
  for (int i = 0; i < count; i++) {
    p++; // skip the comma
    int digits = 0;
    while (p[digits] >= '0' && p[digits] <= '9') {
      digits++;
    }
    if (digits != widths[i]) {
      return false;
    }
    p += digits;
    bool last = i == count - 1;
    if (!(*p == ',' || (last && (*p == '\0' || *p == '\r')))) {
      return false;
    }
  }
  return true;
}

// format: <mode><firmware version>,<steam temp>,<target steam temp>,<hx temp>,<fast heat countdown>,<heating>[,...]
inline bool parseMachineLine(const char *line, MachineData &data) {
  if (!hasExpectedFieldWidths(line)) {
    return false;
  }
  MachineData parsed;
  int heating;
  int fields = sscanf(line, "%c%*[^,],%d,%d,%d,%d,%d", &parsed.mode, &parsed.steamTemp,
                      &parsed.targetSteamTemp, &parsed.hxTemp, &parsed.fastHeatCountdown, &heating);
  if (fields != 6) {
    return false;
  }
  parsed.heating = heating == 1;
  data = parsed;
  return true;
}

inline int medianOf3(int a, int b, int c) {
  if (a > b) { int t = a; a = b; b = t; }
  if (b > c) { b = c; }
  return a > b ? a : b;
}
