// Where the bags and recipes come from: Open Beans (open_beans.c, open_beans_scan.c) when
// OPEN_BEANS_URL is set, otherwise the ones stored on the display (local_source.c),
// edited on its web page. Chosen when the firmware is built; app.c and the screens only
// use what's declared here.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ui.h"

/** The bags as the screens show them, with the source's ids for the bags and recipes. */
typedef struct {
  ui_bean_t beans[UI_MAX_BEANS];
  int bean_ids[UI_MAX_BEANS];
  int recipe_ids[UI_MAX_BEANS][UI_MAX_RECIPES];
  uint8_t count;
} bean_list_t;

/** Called from the source's task, without locks held, whenever the list or its sync state changes. */
typedef void (*bean_changed_cb_t)(void);

/** Called from the source's task once a save is done: ok with the stored values, or not. */
typedef void (*bean_saved_cb_t)(bool ok, int recipe_id, const ui_recipe_t *stored);

/** Which source this build uses. */
ui_bean_source_t bean_source_kind(void);

/** Starts it: Open Beans polls once the network is up, the local source loads from flash. */
void bean_source_start(bean_changed_cb_t changed);

/** Copies the current list. */
void bean_source_get(bean_list_t *out);

/** Fetches now instead of at the next poll, e.g. when the picker opens; nothing to do locally. */
void bean_source_refresh(void);

/** The picker's sync line ("Synced 2 min ago"), "" for the local source. */
void bean_source_sync_text(char *text, size_t size);

/** Saves a recipe's four values; false if a save is already under way or can't start. */
bool bean_source_save(int recipe_id, const ui_recipe_t *recipe, bean_saved_cb_t done);

/** For /diag: the source and how its last sync or save went. */
void bean_source_describe(char *text, size_t size);

/** For the end of /diag: how the last scan went, "" without scanning. */
void bean_source_describe_scan(char *text, size_t size);

/**
 * The list as JSON for GET /api/beans, with the source, the bean and recipe picked (-1
 * for none) and, for the local source, the limits of a recipe's values. Returns the
 * length it needed, like snprintf; out holds less if that's >= size.
 */
size_t bean_source_json(const bean_list_t *list, int picked_bean, int picked_recipe, char *out, size_t size);

// ---- scanning a new bag with the camera: only Open Beans reads labels ----

/** Whether this source scans bags; the camera stays off without. */
bool bean_source_can_scan(void);

typedef struct {
  char brand[48]; // as ui_bean_t holds them
  char name[64];
  char shop_image_url[512]; // "" when the scan found none
  char shop_image_signature[72];
} bean_found_t;

/**
 * Called from the scan task, without locks held: what the scan read, or a title and
 * message for the screen. Not called once the job was cancelled.
 */
typedef void (*bean_scanned_cb_t)(uint32_t job, bool ok, const bean_found_t *found, const char *title,
                                  const char *message);

/** Called from the add task: the new bag's id, or a message for the screen. */
typedef void (*bean_added_cb_t)(uint32_t job, bool ok, int bean_id, const char *message);

/**
 * Sends a bag photo to be read. Takes the JPEG over (kept for bean_source_add, freed by
 * the next scan or bean_source_scan_cancel). Returns the job, 0 if it can't start.
 */
uint32_t bean_source_scan(uint8_t *jpeg, size_t size, bean_scanned_cb_t done);

/** Adds the bag a scan found, with the scan's photo. Returns the job, 0 if it can't start. */
uint32_t bean_source_add(const bean_found_t *found, bean_added_cb_t done);

/** Drops the job under way and the kept photo. */
void bean_source_scan_cancel(void);
