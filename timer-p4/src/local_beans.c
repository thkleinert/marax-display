#include "local_beans.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The file: "MXLB", a version byte, the data, and a CRC-32 of everything before it.
// Numbers are little-endian, text is a length byte and the bytes.
#define FILE_MAGIC "MXLB"
#define FILE_VERSION 1

void local_beans_init(local_beans_t *lb) {
  memset(lb, 0, sizeof(*lb));
  lb->next_id = 1;
}

/**
 * Whether the display's text fonts all draw it: those its names show in (font_sg_semibold_*,
 * font_inter_*), made by tools/make-fonts.sh from its TEXT range: printable ASCII, Latin-1
 * (Inter has no soft hyphen, U+00AD) and a few typographic marks.
 */
static bool drawable(uint32_t cp) {
  static const uint16_t MARKS[] = {0x2009, 0x2013, 0x2014, 0x2018, 0x2019, 0x201C,
                                   0x201D, 0x2026, 0x2190, 0x2192, 0x2212};
  if ((cp >= 0x20 && cp <= 0x7E) || (cp >= 0xA0 && cp <= 0xFF && cp != 0xAD)) return true;
  for (size_t i = 0; i < sizeof(MARKS) / sizeof(MARKS[0]); i++) {
    if (cp == MARKS[i]) return true;
  }
  return false;
}

/** Well-formed UTF-8 of characters the fonts draw. */
static bool clean_text(const char *s, size_t n) {
  for (size_t i = 0; i < n;) {
    unsigned char c = (unsigned char)s[i];
    if (c < 0x80) {
      if (!drawable(c)) return false;
      i++;
      continue;
    }
    size_t len = c >= 0xF0 && c <= 0xF4 ? 4 : c >= 0xE0 ? 3 : c >= 0xC2 && c < 0xE0 ? 2 : 0;
    if (!len || i + len > n) return false;
    uint32_t cp = c & (len == 2 ? 0x1F : len == 3 ? 0x0F : 0x07);
    for (size_t k = 1; k < len; k++) {
      unsigned char cc = (unsigned char)s[i + k];
      if ((cc & 0xC0) != 0x80) return false;
      cp = (cp << 6) | (cc & 0x3F);
    }
    // no overlong forms, surrogates, C1 controls or code points past U+10FFFF
    if ((len == 3 && cp < 0x800) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
        (cp >= 0xD800 && cp <= 0xDFFF) || !drawable(cp)) {
      return false;
    }
    i += len;
  }
  return true;
}

/** Copies text without the spaces around it; an error sentence if it doesn't fit or isn't text. */
static const char *take_text(char *dst, size_t size, const char *src, bool required, const char *what) {
  static char error[96];
  if (!src) src = "";
  while (*src == ' ') src++;
  size_t n = strlen(src);
  while (n > 0 && src[n - 1] == ' ') n--;
  if (required && n == 0) {
    snprintf(error, sizeof(error), "The %s is missing.", what);
    return error;
  }
  if (n >= size) {
    snprintf(error, sizeof(error), "The %s is too long, at most %u bytes.", what, (unsigned)(size - 1));
    return error;
  }
  if (!clean_text(src, n)) {
    snprintf(error, sizeof(error), "The %s has characters the display can't take.", what);
    return error;
  }
  memcpy(dst, src, n);
  dst[n] = '\0';
  return NULL;
}

static float tenths(float v) {
  return roundf(v * 10.0f) / 10.0f;
}

static bool in_range(float v, float min, float max) {
  return isfinite(v) && v >= min - 0.001f && v <= max + 0.001f;
}

/** The four values checked and rounded to tenths of a gram and a setting. */
static const char *take_values(local_recipe_t *r, float dose, float yield, float grind, int32_t time) {
  static char error[96];
  if (!in_range(dose, LOCAL_DOSE_MIN, LOCAL_DOSE_MAX)) {
    snprintf(error, sizeof(error), "The dose must be %g to %g g.", LOCAL_DOSE_MIN, LOCAL_DOSE_MAX);
    return error;
  }
  if (!in_range(yield, LOCAL_YIELD_MIN, LOCAL_YIELD_MAX)) {
    snprintf(error, sizeof(error), "The yield must be %g to %g g.", LOCAL_YIELD_MIN, LOCAL_YIELD_MAX);
    return error;
  }
  if (!in_range(grind, LOCAL_GRIND_MIN, LOCAL_GRIND_MAX)) {
    snprintf(error, sizeof(error), "The grind setting must be %g to %g.", LOCAL_GRIND_MIN, LOCAL_GRIND_MAX);
    return error;
  }
  if (time < LOCAL_TIME_MIN || time > LOCAL_TIME_MAX) {
    snprintf(error, sizeof(error), "The time must be %d to %d s.", LOCAL_TIME_MIN, LOCAL_TIME_MAX);
    return error;
  }
  r->dose = tenths(dose);
  r->yield = tenths(yield);
  r->grind = tenths(grind);
  r->time = time;
  return NULL;
}

int local_beans_find_bag(const local_beans_t *lb, int32_t id) {
  for (int b = 0; b < lb->count; b++) {
    if (lb->bags[b].id == id) return b;
  }
  return -1;
}

int local_beans_find_recipe(const local_beans_t *lb, int32_t id, int *recipe) {
  for (int b = 0; b < lb->count; b++) {
    for (int i = 0; i < lb->bags[b].recipe_count; i++) {
      if (lb->bags[b].recipes[i].id == id) {
        if (recipe) *recipe = i;
        return b;
      }
    }
  }
  return -1;
}

static const char *take_bag_names(local_bag_t *bag, const char *roaster, const char *name) {
  const char *err = take_text(bag->roaster, sizeof(bag->roaster), roaster, false, "roaster");
  return err ? err : take_text(bag->name, sizeof(bag->name), name, true, "bean's name");
}

const char *local_beans_add_bag(local_beans_t *lb, const char *roaster, const char *name, int32_t *id) {
  static char error[64];
  if (lb->count >= LOCAL_MAX_BAGS) {
    snprintf(error, sizeof(error), "There are %d bags already, delete one first.", LOCAL_MAX_BAGS);
    return error;
  }
  local_bag_t bag;
  memset(&bag, 0, sizeof(bag));
  const char *err = take_bag_names(&bag, roaster, name);
  if (err) return err;
  bag.id = lb->next_id++;
  lb->bags[lb->count++] = bag;
  if (id) *id = bag.id;
  return NULL;
}

const char *local_beans_rename_bag(local_beans_t *lb, int32_t id, const char *roaster, const char *name) {
  int b = local_beans_find_bag(lb, id);
  if (b < 0) return "There's no such bag.";
  local_bag_t bag = lb->bags[b];
  const char *err = take_bag_names(&bag, roaster, name);
  if (err) return err;
  lb->bags[b] = bag;
  return NULL;
}

const char *local_beans_delete_bag(local_beans_t *lb, int32_t id) {
  int b = local_beans_find_bag(lb, id);
  if (b < 0) return "There's no such bag.";
  memmove(&lb->bags[b], &lb->bags[b + 1], (size_t)(lb->count - b - 1) * sizeof(lb->bags[0]));
  lb->count--;
  memset(&lb->bags[lb->count], 0, sizeof(lb->bags[0]));
  return NULL;
}

static const char *take_recipe(local_recipe_t *r, const local_recipe_t *values) {
  const char *err = take_text(r->name, sizeof(r->name), values->name, true, "recipe's name");
  return err ? err : take_values(r, values->dose, values->yield, values->grind, values->time);
}

const char *local_beans_add_recipe(local_beans_t *lb, int32_t bag_id, const local_recipe_t *values, int32_t *id) {
  static char error[64];
  int b = local_beans_find_bag(lb, bag_id);
  if (b < 0) return "There's no such bag.";
  local_bag_t *bag = &lb->bags[b];
  if (bag->recipe_count >= LOCAL_MAX_RECIPES) {
    snprintf(error, sizeof(error), "This bag has %d recipes already, delete one first.", LOCAL_MAX_RECIPES);
    return error;
  }
  local_recipe_t r;
  memset(&r, 0, sizeof(r));
  const char *err = take_recipe(&r, values);
  if (err) return err;
  r.id = lb->next_id++;
  bag->recipes[bag->recipe_count++] = r;
  if (id) *id = r.id;
  return NULL;
}

const char *local_beans_update_recipe(local_beans_t *lb, int32_t id, const local_recipe_t *values) {
  int i;
  int b = local_beans_find_recipe(lb, id, &i);
  if (b < 0) return "There's no such recipe.";
  local_recipe_t r = lb->bags[b].recipes[i];
  const char *err = take_recipe(&r, values);
  if (err) return err;
  lb->bags[b].recipes[i] = r;
  return NULL;
}

const char *local_beans_set_values(local_beans_t *lb, int32_t id, float dose, float yield, float grind, int32_t time) {
  int i;
  int b = local_beans_find_recipe(lb, id, &i);
  if (b < 0) return "There's no such recipe.";
  local_recipe_t r = lb->bags[b].recipes[i];
  const char *err = take_values(&r, dose, yield, grind, time);
  if (err) return err;
  lb->bags[b].recipes[i] = r;
  return NULL;
}

const char *local_beans_delete_recipe(local_beans_t *lb, int32_t id) {
  int i;
  int b = local_beans_find_recipe(lb, id, &i);
  if (b < 0) return "There's no such recipe.";
  local_bag_t *bag = &lb->bags[b];
  memmove(&bag->recipes[i], &bag->recipes[i + 1], (size_t)(bag->recipe_count - i - 1) * sizeof(bag->recipes[0]));
  bag->recipe_count--;
  memset(&bag->recipes[bag->recipe_count], 0, sizeof(bag->recipes[0]));
  return NULL;
}

bool local_beans_parse_number(const char *text, float *value) {
  char buf[24];
  size_t n = 0;
  bool digits = false, point = false;
  for (const char *p = text; *p; p++) {
    char c = *p;
    if (c == ' ' && (n == 0 || !p[1])) continue; // around the number
    if (c == ',') c = '.';
    if (c == '.') {
      if (point) return false;
      point = true;
    } else if (c >= '0' && c <= '9') {
      digits = true;
    } else if (!(c == '-' && n == 0)) {
      return false; // no exponents, "inf" or "nan"
    }
    if (n + 1 >= sizeof(buf)) return false;
    buf[n++] = c;
  }
  buf[n] = '\0';
  if (!digits) return false;
  *value = strtof(buf, NULL);
  return true;
}

// ---- the file ----

static uint32_t crc32(const uint8_t *data, size_t size) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < size; i++) {
    crc ^= data[i];
    for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
  }
  return ~crc;
}

typedef struct {
  uint8_t *data;
  size_t size, used;
  bool full;
} writer_t;

static void put(writer_t *w, const void *bytes, size_t n) {
  if (w->used + n > w->size) {
    w->full = true;
    return;
  }
  memcpy(w->data + w->used, bytes, n);
  w->used += n;
}

static void put_u32(writer_t *w, uint32_t v) {
  uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
  put(w, b, 4);
}

static void put_float(writer_t *w, float v) {
  uint32_t bits;
  memcpy(&bits, &v, 4);
  put_u32(w, bits);
}

static void put_text(writer_t *w, const char *s) {
  uint8_t n = (uint8_t)strlen(s); // every field is shorter than 256
  put(w, &n, 1);
  put(w, s, n);
}

size_t local_beans_encode(const local_beans_t *lb, uint8_t *out, size_t size) {
  writer_t w = {out, size, 0, false};
  uint8_t version = FILE_VERSION;
  put(&w, FILE_MAGIC, 4);
  put(&w, &version, 1);
  put_u32(&w, (uint32_t)lb->next_id);
  put(&w, &lb->count, 1);
  for (int b = 0; b < lb->count; b++) {
    const local_bag_t *bag = &lb->bags[b];
    put_u32(&w, (uint32_t)bag->id);
    put_text(&w, bag->roaster);
    put_text(&w, bag->name);
    put(&w, &bag->recipe_count, 1);
    for (int i = 0; i < bag->recipe_count; i++) {
      const local_recipe_t *r = &bag->recipes[i];
      put_u32(&w, (uint32_t)r->id);
      put_text(&w, r->name);
      put_float(&w, r->dose);
      put_float(&w, r->yield);
      put_float(&w, r->grind);
      put_u32(&w, (uint32_t)r->time);
    }
  }
  put_u32(&w, crc32(out, w.used));
  return w.full ? 0 : w.used;
}

typedef struct {
  const uint8_t *data;
  size_t size, used;
  bool bad;
} reader_t;

static void get(reader_t *r, void *bytes, size_t n) {
  if (r->used + n > r->size) {
    r->bad = true;
    memset(bytes, 0, n);
    return;
  }
  memcpy(bytes, r->data + r->used, n);
  r->used += n;
}

static uint32_t get_u32(reader_t *r) {
  uint8_t b[4];
  get(r, b, 4);
  return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

static float get_float(reader_t *r) {
  uint32_t bits = get_u32(r);
  float v;
  memcpy(&v, &bits, 4);
  return v;
}

/** Text into a buffer of size bytes, read as it would be from a form; NULL if it doesn't fit. */
static const char *get_text(reader_t *r, char *buf, size_t size) {
  uint8_t n;
  get(r, &n, 1);
  if (r->bad || n >= size || r->used + n > r->size) {
    r->bad = true;
    return NULL;
  }
  memcpy(buf, r->data + r->used, n);
  buf[n] = '\0';
  r->used += n;
  return buf;
}

bool local_beans_decode(local_beans_t *lb, const uint8_t *data, size_t size) {
  local_beans_init(lb);
  if (size < 4 + 1 + 4 + 1 + 4 || memcmp(data, FILE_MAGIC, 4) != 0 || data[4] != FILE_VERSION) return false;
  reader_t tail = {data + size - 4, 4, 0, false};
  if (get_u32(&tail) != crc32(data, size - 4)) return false;

  // read through the same checks the changes make, so a file can't bring anything the
  // web page couldn't
  reader_t r = {data, size - 4, 5, false};
  int32_t next_id = (int32_t)get_u32(&r);
  uint8_t count;
  get(&r, &count, 1);
  bool ok = !r.bad && count <= LOCAL_MAX_BAGS && next_id > 0;
  char roaster[256], name[256];
  for (int b = 0; ok && b < count; b++) {
    int32_t bag_id = (int32_t)get_u32(&r);
    const char *ro = get_text(&r, roaster, sizeof(roaster));
    const char *na = get_text(&r, name, sizeof(name));
    uint8_t recipes;
    get(&r, &recipes, 1);
    ok = !r.bad && bag_id > 0 && bag_id < next_id && local_beans_find_bag(lb, bag_id) < 0 &&
         local_beans_find_recipe(lb, bag_id, NULL) < 0 && recipes <= LOCAL_MAX_RECIPES &&
         local_beans_add_bag(lb, ro, na, NULL) == NULL;
    if (!ok) break;
    local_bag_t *bag = &lb->bags[lb->count - 1];
    bag->id = bag_id;
    for (int i = 0; ok && i < recipes; i++) {
      local_recipe_t values;
      memset(&values, 0, sizeof(values));
      int32_t recipe_id = (int32_t)get_u32(&r);
      const char *rn = get_text(&r, name, sizeof(name));
      ok = rn && strlen(rn) < sizeof(values.name);
      if (ok) memcpy(values.name, rn, strlen(rn) + 1);
      values.dose = get_float(&r);
      values.yield = get_float(&r);
      values.grind = get_float(&r);
      values.time = (int32_t)get_u32(&r);
      ok = ok && !r.bad && recipe_id > 0 && recipe_id < next_id && local_beans_find_bag(lb, recipe_id) < 0 &&
           local_beans_find_recipe(lb, recipe_id, NULL) < 0 &&
           local_beans_add_recipe(lb, bag_id, &values, NULL) == NULL;
      if (ok) bag->recipes[bag->recipe_count - 1].id = recipe_id;
    }
  }
  if (!ok || r.used != r.size) {
    local_beans_init(lb);
    return false;
  }
  lb->next_id = next_id;
  return true;
}

size_t local_beans_json_string(char *out, size_t size, const char *text) {
  size_t n = 0;
#define EMIT(c)                     \
  do {                              \
    if (n + 1 < size) out[n] = (c); \
    n++;                            \
  } while (0)
  EMIT('"');
  for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
    if (*p == '"' || *p == '\\') {
      EMIT('\\');
      EMIT((char)*p);
    } else if (*p < 0x20) {
      char hex[7];
      snprintf(hex, sizeof(hex), "\\u%04x", *p);
      for (int k = 0; k < 6; k++) EMIT(hex[k]);
    } else {
      EMIT((char)*p);
    }
  }
  EMIT('"');
#undef EMIT
  if (size) out[n < size ? n : size - 1] = '\0';
  return n;
}
