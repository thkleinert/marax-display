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

#include "bean_source.h"

// what a scan found and the callbacks, as the bean source declares them
typedef bean_found_t open_beans_found_t;
typedef bean_scanned_cb_t open_beans_scanned_cb_t;
typedef bean_added_cb_t open_beans_added_cb_t;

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
