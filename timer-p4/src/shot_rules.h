// The target zone of a shot, how a pulled shot compares to it and which grind setting
// to suggest. Plain C, tested on a PC: test/shot_rules_test.cpp.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SHOT_TOLERANCE 3     // s around the recipe's time that count as on target
#define SHOT_DEFAULT_MIN 25  // s, target zone without a recipe (the OLED version's zone)
#define SHOT_DEFAULT_MAX 35
#define SHOT_RECIPE_MAX 90   // s, longer recipe times are filter brews, not espresso targets
#define SHOT_BAR_SECONDS 40  // s, a full progress bar unless the zone needs more

typedef struct {
  int min; // s
  int max;
  int recipe; // s, the recipe's time the zone is built around, 0 for the default zone
} shot_target_t;

typedef enum {
  SHOT_ON_TARGET,
  SHOT_TOO_FAST,
  SHOT_TOO_SLOW,
} shot_verdict_t;

/** The zone around a recipe's time, or the default zone for 0 or a filter time. */
shot_target_t shot_target_for(int recipe_time);

/** Seconds a full progress bar stands for: 40, or more when the zone reaches past 35 s. */
int shot_bar_seconds(shot_target_t target);

/** Inside the zone from its first to its last whole second counts as on target. */
shot_verdict_t shot_judge(uint32_t shot_ms, shot_target_t target);

/**
 * The grind setting to try next, false when there's nothing to suggest. A lower setting
 * grinds finer: a slow shot goes one step coarser, a fast one one step finer, within the
 * recipe's limits.
 */
bool shot_suggest_grind(shot_verdict_t verdict, float grind, float step, float min, float max, float *suggested);

#ifdef __cplusplus
}
#endif
