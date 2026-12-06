// Checks the parser of the machine's serial output.
// Build and run on a computer:  g++ -std=c++17 -I timer-p4/src test/machine_test.cpp -o /tmp/machine_test && /tmp/machine_test
#include <cstdio>
#include "machine.h"

static int failures = 0;

static void expect(const char *name, bool got, bool want) {
  bool ok = got == want;
  if (!ok) failures++;
  printf("%-4s %-58s got %-5s want %s\n", ok ? "ok" : "FAIL", name, got ? "true" : "false", want ? "true" : "false");
}

static bool parses(const char *line) {
  MachineData data;
  return parseMachineLine(line, data);
}

int main() {
  MachineData d = {};
  expect("normal line", parseMachineLine("C1.06,116,124,093,0840,1,0", d), true);
  expect("  fields", d.mode == 'C' && d.steamTemp == 116 && d.targetSteamTemp == 124 && d.hxTemp == 93 &&
                         d.fastHeatCountdown == 840 && d.heating, true);
  expect("steam priority, CR at the end", parseMachineLine("V1.22,027,000,024,0000,0,0\r", d), true);
  expect("  fields", d.mode == 'V' && d.hxTemp == 24 && !d.heating, true);
  expect("without the last field", parses("C1.06,116,124,093,0840,1"), true);
  expect("without the last field, CR at the end", parses("C1.06,116,124,093,0840,1\r"), true);

  // lost bytes, which a plain sscanf accepts with a wrong hx temperature
  expect("hx lost a digit: \"06\" would read as 6 °C", parses("C1.06,116,124,06,0840,1,0"), false);
  expect("steam target lost: countdown 840 would be the hx", parses("C1.06,116,096,0840,1,0"), false);
  expect("line starting mid-line after a restart", parses("16,124,096,0840,1,0"), false);
  expect("line starting at the steam target", parses("124,096,0840,1,0"), false);
  expect("countdown lost a digit", parses("C1.06,116,124,093,840,1,0"), false);
  expect("comma before the last field lost", parses("C1.06,116,124,093,0840,10"), false);
  expect("line ends after the countdown", parses("C1.06,116,124,093,0840"), false);
  expect("two lines run together", parses("C1.06,116,124,0C1.06,116,124,096,0840,1,0"), false);
  expect("empty line", parses(""), false);
  expect("no mode and firmware", parses(",116,124,093,0840,1,0"), false);

  expect("median of 1,2,3 in any order", medianOf3(1, 2, 3) == 2 && medianOf3(3, 2, 1) == 2 &&
                                             medianOf3(2, 3, 1) == 2 && medianOf3(3, 1, 2) == 2, true);
  expect("median ignores one low outlier", medianOf3(96, 6, 96) == 96, true);
  expect("median ignores one high outlier", medianOf3(20, 20, 124) == 20, true);

  printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
  return failures ? 1 : 0;
}
