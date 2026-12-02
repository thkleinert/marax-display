#include "shot_rules.h"

shot_target_t shot_target_for(int recipe_time) {
  if (recipe_time <= SHOT_TOLERANCE || recipe_time > SHOT_RECIPE_MAX) {
    shot_target_t zone = {SHOT_DEFAULT_MIN, SHOT_DEFAULT_MAX, 0};
    return zone;
  }
  shot_target_t zone = {recipe_time - SHOT_TOLERANCE, recipe_time + SHOT_TOLERANCE, recipe_time};
  return zone;
}

int shot_bar_seconds(shot_target_t target) {
  // at least 5 s of bar after the zone, rounded up to whole 10 s
  int needed = (target.max + 5 + 9) / 10 * 10;
  return needed > SHOT_BAR_SECONDS ? needed : SHOT_BAR_SECONDS;
}

shot_verdict_t shot_judge(uint32_t shot_ms, shot_target_t target) {
  if (shot_ms < (uint32_t)target.min * 1000) return SHOT_TOO_FAST;
  if (shot_ms >= (uint32_t)(target.max + 1) * 1000) return SHOT_TOO_SLOW;
  return SHOT_ON_TARGET;
}

bool shot_suggest_grind(shot_verdict_t verdict, float grind, float step, float min, float max, float *suggested) {
  if (verdict == SHOT_ON_TARGET || step <= 0) return false;
  float next = verdict == SHOT_TOO_SLOW ? grind + step : grind - step;
  // a little slack: 0.1 steps don't add up exactly in float
  float slack = step / 100;
  if (next < min - slack || next > max + slack) return false;
  *suggested = next;
  return true;
}
