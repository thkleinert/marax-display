// Checks the shot target zone, the verdict and the grind suggestion of the P4 display.
// Build and run on a computer:
//   g++ -std=c++17 -I timer-p4/src test/shot_rules_test.cpp timer-p4/src/shot_rules.c -o /tmp/shot_rules_test && /tmp/shot_rules_test
#include <cstdio>
#include "shot_rules.h"

static int failures = 0;

static void expect(const char *name, long got, long want) {
  bool ok = got == want;
  if (!ok) failures++;
  printf("%-4s %-52s got %-6ld want %ld\n", ok ? "ok" : "FAIL", name, got, want);
}

int main() {
  shot_target_t t = shot_target_for(28);
  expect("zone starts 3 s before the recipe", t.min, 25);
  expect("zone ends 3 s after the recipe", t.max, 31);
  expect("zone remembers the recipe", t.recipe, 28);

  t = shot_target_for(0);
  expect("without a recipe the old zone starts at 25 s", t.min, 25);
  expect("and ends at 35 s", t.max, 35);
  expect("and has no recipe", t.recipe, 0);
  expect("a filter time gives the default zone", shot_target_for(180).max, 35);
  expect("90 s still counts as a shot", shot_target_for(90).recipe, 90);

  expect("bar stays at 40 s for espresso", shot_bar_seconds(shot_target_for(28)), 40);
  expect("bar stays at 40 s for the default zone", shot_bar_seconds(shot_target_for(0)), 40);
  expect("bar grows for a long recipe", shot_bar_seconds(shot_target_for(45)), 60);

  t = shot_target_for(28);
  expect("24.9 s is too fast", shot_judge(24900, t), SHOT_TOO_FAST);
  expect("25.0 s is on target", shot_judge(25000, t), SHOT_ON_TARGET);
  expect("31.9 s is still on target", shot_judge(31900, t), SHOT_ON_TARGET);
  expect("32.0 s is too slow", shot_judge(32000, t), SHOT_TOO_SLOW);

  float g = 0;
  expect("slow shot suggests something", shot_suggest_grind(SHOT_TOO_SLOW, 12, 1, 0, 25, &g), true);
  expect("slow shot goes coarser, a higher number", g, 13);
  expect("fast shot suggests something", shot_suggest_grind(SHOT_TOO_FAST, 12, 1, 0, 25, &g), true);
  expect("fast shot goes finer, a lower number", g, 11);
  expect("step of 2 goes by 2", (shot_suggest_grind(SHOT_TOO_SLOW, 12, 2, 0, 25, &g), g), 14);
  expect("on target suggests nothing", shot_suggest_grind(SHOT_ON_TARGET, 12, 1, 0, 25, &g), false);
  expect("no suggestion past the finest setting", shot_suggest_grind(SHOT_TOO_FAST, 0, 1, 0, 25, &g), false);
  expect("no suggestion past the coarsest setting", shot_suggest_grind(SHOT_TOO_SLOW, 25, 1, 0, 25, &g), false);
  expect("half steps work", (shot_suggest_grind(SHOT_TOO_FAST, 12.5f, 0.5f, 0, 25, &g), (long)(g * 10)), 120);
  expect("the last 0.1 step to the limit is allowed", shot_suggest_grind(SHOT_TOO_SLOW, 2.9f, 0.1f, 0, 3, &g), true);
  expect("no suggestion without a step", shot_suggest_grind(SHOT_TOO_SLOW, 12, 0, 0, 25, &g), false);

  printf("\n%s\n", failures ? "FAILED" : "all passed");
  return failures ? 1 : 0;
}
