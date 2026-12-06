// Beans and recipes stored on the display, the bean source without Open Beans. They live
// in /beans/beans.bin on a LittleFS file system in the "storage" partition (see
// partitions.csv), are kept in PSRAM while running, and are changed on the web page
// (web.cpp) and by the display's recipe editor and grind suggestion. One task of its own
// mounts the file system, loads the file and writes every change back.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bean_source.h"
#include "local_beans.h"

/** Mounts the file system and loads the beans in a task of its own; changed is called once they're in. */
void local_source_start(bean_changed_cb_t changed);

void local_source_get(bean_list_t *out);
bool local_source_save(int recipe_id, const ui_recipe_t *recipe, bean_saved_cb_t done);
void local_source_describe(char *text, size_t size);

/** A change to the stored beans: NULL when done, or a sentence why not (lb unchanged then). */
typedef const char *(*local_edit_t)(local_beans_t *lb, void *arg);

/**
 * Makes a change and waits until it's written to flash and the display shows it; returns
 * NULL, or a sentence why not. *refused tells whether the change itself was refused (as
 * opposed to storing it failing). Called from the web server's task.
 */
const char *local_source_edit(local_edit_t edit, void *arg, bool *refused);
