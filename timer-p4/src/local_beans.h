// Beans and recipes stored on the display itself, for running without Open Beans: the
// bags, their recipes, checks for what the web page sends, and the file they're kept in.
// Plain C, tested on a PC: test/local_beans_test.cpp.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LOCAL_MAX_BAGS 12   // as many as the picker shows
#define LOCAL_MAX_RECIPES 6 // per bag
#define LOCAL_ROASTER_SIZE 48 // bytes with the terminating zero, as the screens hold them
#define LOCAL_NAME_SIZE 64
#define LOCAL_RECIPE_NAME_SIZE 40

// What a recipe value may be, and the steps the display's editor and grind suggestion use
#define LOCAL_DOSE_MIN 3.0f // g
#define LOCAL_DOSE_MAX 60.0f
#define LOCAL_DOSE_STEP 0.1f
#define LOCAL_YIELD_MIN 5.0f // g
#define LOCAL_YIELD_MAX 1000.0f
#define LOCAL_YIELD_STEP 0.5f
#define LOCAL_GRIND_MIN 0.0f
#define LOCAL_GRIND_MAX 100.0f
#define LOCAL_GRIND_STEP 0.5f
#define LOCAL_TIME_MIN 5 // s
#define LOCAL_TIME_MAX 600
#define LOCAL_TIME_STEP 1

// The largest file local_beans_encode writes
#define LOCAL_FILE_MAX 8192

typedef struct {
  int32_t id;
  char name[LOCAL_RECIPE_NAME_SIZE];
  float dose;  // g
  float yield; // g
  float grind;
  int32_t time; // s
} local_recipe_t;

typedef struct {
  int32_t id;
  char roaster[LOCAL_ROASTER_SIZE]; // may be empty
  char name[LOCAL_NAME_SIZE];
  local_recipe_t recipes[LOCAL_MAX_RECIPES];
  uint8_t recipe_count;
} local_bag_t;

typedef struct {
  local_bag_t bags[LOCAL_MAX_BAGS];
  uint8_t count;
  int32_t next_id; // bags and recipes share the ids, which are never used twice
} local_beans_t;

/** No bags; ids start at 1. */
void local_beans_init(local_beans_t *lb);

// The changes the web page and the display make. Each returns NULL when done, or a
// sentence for the person saying why not, and then leaves lb unchanged. Text is
// trimmed; it must be UTF-8 without control characters and fit its field.

/** Adds a bag; *id gets its id. */
const char *local_beans_add_bag(local_beans_t *lb, const char *roaster, const char *name, int32_t *id);
const char *local_beans_rename_bag(local_beans_t *lb, int32_t id, const char *roaster, const char *name);
/** Deletes a bag with its recipes. */
const char *local_beans_delete_bag(local_beans_t *lb, int32_t id);

/** Adds a recipe to a bag; *id gets its id. */
const char *local_beans_add_recipe(local_beans_t *lb, int32_t bag_id, const local_recipe_t *values, int32_t *id);
/** Changes a recipe's name and values; values->id is ignored. */
const char *local_beans_update_recipe(local_beans_t *lb, int32_t id, const local_recipe_t *values);
/** Changes only the four values, as the display's editor and grind suggestion do. */
const char *local_beans_set_values(local_beans_t *lb, int32_t id, float dose, float yield, float grind, int32_t time);
const char *local_beans_delete_recipe(local_beans_t *lb, int32_t id);

/** Where a bag or a recipe is, -1 if there's none with that id. */
int local_beans_find_bag(const local_beans_t *lb, int32_t id);
int local_beans_find_recipe(const local_beans_t *lb, int32_t id, int *recipe);

/** Reads a number from a form field ("18", "18.5", "18,5"); false if it isn't one. */
bool local_beans_parse_number(const char *text, float *value);

/** Writes the file; returns its length, 0 if size is too small (LOCAL_FILE_MAX always fits). */
size_t local_beans_encode(const local_beans_t *lb, uint8_t *out, size_t size);

/**
 * Reads a file local_beans_encode wrote. False, with lb holding no bags, if it's damaged,
 * from an unknown version or holds anything the changes above wouldn't allow.
 */
bool local_beans_decode(local_beans_t *lb, const uint8_t *data, size_t size);

/**
 * Writes text as a JSON string with its quotes; returns the length it needed, like
 * snprintf (out holds less if that's >= size).
 */
size_t local_beans_json_string(char *out, size_t size, const char *text);

#ifdef __cplusplus
}
#endif
