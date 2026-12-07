// The bean source this build uses: Open Beans with OPEN_BEANS_URL set, else the beans
// stored on the display. OPEN_BEANS_URL is fixed at build time, so each call goes
// straight to one of the two.

#include "bean_source.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "local_beans.h"
#include "local_source.h"
#include "open_beans.h"
#include "open_beans_scan.h"

static bool open_beans(void) {
  return open_beans_enabled();
}

ui_bean_source_t bean_source_kind(void) {
  return open_beans() ? UI_BEANS_OPEN_BEANS : UI_BEANS_LOCAL;
}

void bean_source_start(bean_changed_cb_t changed) {
  if (open_beans()) {
    open_beans_start(changed);
  } else {
    local_source_start(changed);
  }
}

void bean_source_get(bean_list_t *out) {
  if (open_beans()) {
    open_beans_get(out);
  } else {
    local_source_get(out);
  }
}

void bean_source_refresh(void) {
  if (open_beans()) open_beans_refresh();
}

void bean_source_sync_text(char *text, size_t size) {
  if (open_beans()) {
    open_beans_sync_text(text, size);
  } else if (size) {
    text[0] = '\0';
  }
}

bool bean_source_save(int recipe_id, const ui_recipe_t *recipe, bean_saved_cb_t done) {
  return open_beans() ? open_beans_save(recipe_id, recipe, done) : local_source_save(recipe_id, recipe, done);
}

void bean_source_describe(char *text, size_t size) {
  if (open_beans()) {
    open_beans_describe(text, size);
  } else {
    local_source_describe(text, size);
  }
}

void bean_source_describe_scan(char *text, size_t size) {
  if (open_beans()) {
    open_beans_scan_describe(text, size);
  } else if (size) {
    text[0] = '\0';
  }
}

bool bean_source_can_scan(void) {
  return open_beans();
}

uint32_t bean_source_scan(uint8_t *jpeg, size_t size, bean_scanned_cb_t done) {
  if (open_beans()) return open_beans_scan(jpeg, size, done);
  free(jpeg);
  return 0;
}

uint32_t bean_source_add(const bean_found_t *found, bean_added_cb_t done) {
  return open_beans() ? open_beans_add(found, done) : 0;
}

void bean_source_scan_cancel(void) {
  if (open_beans()) open_beans_scan_cancel();
}

// ---- GET /api/beans ----

typedef struct {
  char *out;
  size_t size, used;
} json_t;

static void add(json_t *j, const char *format, ...) __attribute__((format(printf, 2, 3)));
static void add(json_t *j, const char *format, ...) {
  va_list args;
  va_start(args, format);
  int n = vsnprintf(j->used < j->size ? j->out + j->used : NULL, j->used < j->size ? j->size - j->used : 0, format,
                    args);
  va_end(args);
  if (n > 0) j->used += (size_t)n;
}

static void add_string(json_t *j, const char *text) {
  j->used += local_beans_json_string(j->used < j->size ? j->out + j->used : NULL,
                                     j->used < j->size ? j->size - j->used : 0, text);
}

size_t bean_source_json(const bean_list_t *list, int picked_bean, int picked_recipe, char *out, size_t size) {
  json_t j = {out, size, 0};
  bool local = bean_source_kind() == UI_BEANS_LOCAL;
  add(&j, "{\"source\":\"%s\",\"picked\":{\"bean\":%d,\"recipe\":%d},", local ? "local" : "open-beans", picked_bean,
      picked_recipe);
  if (local) {
    add(&j,
        "\"limits\":{\"bags\":%d,\"recipes\":%d,\"roaster\":%d,\"name\":%d,\"recipeName\":%d,"
        "\"dose\":[%g,%g,%g],\"yield\":[%g,%g,%g],\"grind\":[%g,%g,%g],\"time\":[%d,%d,%d]},",
        LOCAL_MAX_BAGS, LOCAL_MAX_RECIPES, LOCAL_ROASTER_SIZE - 1, LOCAL_NAME_SIZE - 1, LOCAL_RECIPE_NAME_SIZE - 1,
        (double)LOCAL_DOSE_MIN, (double)LOCAL_DOSE_MAX, (double)LOCAL_DOSE_STEP, (double)LOCAL_YIELD_MIN,
        (double)LOCAL_YIELD_MAX, (double)LOCAL_YIELD_STEP, (double)LOCAL_GRIND_MIN, (double)LOCAL_GRIND_MAX,
        (double)LOCAL_GRIND_STEP, LOCAL_TIME_MIN, LOCAL_TIME_MAX, LOCAL_TIME_STEP);
  }
  add(&j, "\"beans\":[");
  for (int b = 0; b < list->count; b++) {
    const ui_bean_t *bean = &list->beans[b];
    add(&j, "%s{\"id\":%d,\"roaster\":", b ? "," : "", list->bean_ids[b]);
    add_string(&j, bean->brand);
    add(&j, ",\"name\":");
    add_string(&j, bean->name);
    add(&j, ",\"recipes\":[");
    for (int i = 0; i < bean->recipe_count; i++) {
      const ui_recipe_t *r = &bean->recipes[i];
      add(&j, "%s{\"id\":%d,\"name\":", i ? "," : "", list->recipe_ids[b][i]);
      add_string(&j, r->name);
      add(&j, ",\"dose\":%g,\"yield\":%g,\"grind\":%g,\"time\":%d}", (double)r->dose, (double)r->yield,
          (double)r->grind, r->time);
    }
    add(&j, "]}");
  }
  add(&j, "]}");
  return j.used;
}
