// Scanning a new bag with Open Beans, through its display API (OPEN_BEANS_URL and
// OPEN_BEANS_TOKEN in secrets.h):
//
//   POST /api/display/scan   the photo as the body: brand, name and the shop photo it read
//   POST /api/display/beans  brand, name, the shop photo and the photo: adds an open bag
//
// Each runs in a task of its own; a scan can take up to 2.5 minutes on the server.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
  char brand[48]; // as ui_bean_t holds them
  char name[64];
  char shop_image_url[512]; // "" when the scan found none
  char shop_image_signature[72];
} open_beans_found_t;

/**
 * Called from the scan task, without locks held: what Open Beans read, or a title and
 * message for the screen. Not called once the job was cancelled.
 */
typedef void (*open_beans_scanned_cb_t)(uint32_t job, bool ok, const open_beans_found_t *found, const char *title,
                                        const char *message);

/** Called from the add task: the new bag's Open Beans id, or a message for the screen. */
typedef void (*open_beans_added_cb_t)(uint32_t job, bool ok, int bean_id, const char *message);

/**
 * Sends a bag photo to be read. Takes the JPEG over (it's kept for open_beans_add and
 * freed by the next scan or open_beans_scan_cancel). Returns the job, 0 if it can't start.
 */
uint32_t open_beans_scan(uint8_t *jpeg, size_t size, open_beans_scanned_cb_t done);

/** Adds the bag a scan found, with the scan's photo. Returns the job, 0 if it can't start. */
uint32_t open_beans_add(const open_beans_found_t *found, open_beans_added_cb_t done);

/** The last request's result, for /diag. */
void open_beans_scan_describe(char *text, size_t size);

/** Drops the job under way (a scan stops waiting within a second) and the kept photo. */
void open_beans_scan_cancel(void);
