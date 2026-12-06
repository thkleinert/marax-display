// The open bags and their recipes from Open Beans, through its display API
// (OPEN_BEANS_URL and OPEN_BEANS_TOKEN in secrets.h; an empty OPEN_BEANS_URL turns
// Open Beans off: no requests, and the calls below do nothing):
//
//   GET   /api/display               polled every minute, a 304 while nothing changed
//   GET   /api/display/images/<key>?size=240  each bag photo once, as a PNG thumbnail
//   PATCH /api/display/recipes/<id>  an edited recipe or a taken grind suggestion
//   (scanning a new bag: open_beans_scan.h)
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ui.h"

typedef struct {
  ui_bean_t beans[UI_MAX_BEANS];
  int bean_ids[UI_MAX_BEANS];
  int recipe_ids[UI_MAX_BEANS][UI_MAX_RECIPES];
  char image_paths[UI_MAX_BEANS][128]; // the photo's path on the display API, "" without one
  uint8_t count;
  int64_t synced_us; // esp_timer time of the last successful fetch, -1 never
  bool failing;      // the last fetch failed
} open_beans_list_t;

/** Called from the fetch task, without locks held, whenever the list or its sync state changes. */
typedef void (*open_beans_changed_cb_t)(void);

/** Called from the save task when Open Beans answered: ok with the stored values, or not. */
typedef void (*open_beans_saved_cb_t)(bool ok, int recipe_id, const ui_recipe_t *stored);

/** Whether OPEN_BEANS_URL is set. */
bool open_beans_enabled(void);

/** Starts polling once the network is up. */
void open_beans_start(open_beans_changed_cb_t changed);

/** Copies the current list. */
void open_beans_get(open_beans_list_t *out);

/** Writes the sync state, for the status page. */
void open_beans_describe(char *text, size_t size);

/** Fetches now instead of waiting for the next poll, e.g. when the picker opens. */
void open_beans_refresh(void);

/** Sends a recipe's four values; false if a save is already under way. */
bool open_beans_save(int recipe_id, const ui_recipe_t *recipe, open_beans_saved_cb_t done);
