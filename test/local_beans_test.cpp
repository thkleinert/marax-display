// Checks the beans and recipes stored on the display: the changes the web page makes,
// what they refuse, and the file they're kept in.
// Build and run on a computer:
//   g++ -std=c++17 -I timer-p4/src test/local_beans_test.cpp timer-p4/src/local_beans.c -o /tmp/local_beans_test && /tmp/local_beans_test
#include <cmath>
#include <cstdio>
#include <cstring>
#include "local_beans.h"

static int failures = 0;

static void expect(const char *name, long got, long want) {
  bool ok = got == want;
  if (!ok) failures++;
  printf("%-4s %-60s got %-6ld want %ld\n", ok ? "ok" : "FAIL", name, got, want);
}

static void expect_text(const char *name, const char *got, const char *want) {
  bool ok = (got && want) ? strcmp(got, want) == 0 : got == want;
  if (!ok) failures++;
  printf("%-4s %-60s got \"%s\" want \"%s\"\n", ok ? "ok" : "FAIL", name, got ? got : "(none)", want ? want : "(none)");
}

static local_recipe_t recipe(const char *name, float dose, float yield, float grind, int time) {
  local_recipe_t r;
  memset(&r, 0, sizeof(r));
  snprintf(r.name, sizeof(r.name), "%s", name);
  r.dose = dose;
  r.yield = yield;
  r.grind = grind;
  r.time = time;
  return r;
}

/** Field by field: struct padding may differ. */
static bool same(const local_beans_t *a, const local_beans_t *b) {
  if (a->count != b->count || a->next_id != b->next_id) return false;
  for (int i = 0; i < a->count; i++) {
    const local_bag_t *x = &a->bags[i], *y = &b->bags[i];
    if (x->id != y->id || strcmp(x->roaster, y->roaster) || strcmp(x->name, y->name) || x->recipe_count != y->recipe_count) return false;
    for (int k = 0; k < x->recipe_count; k++) {
      const local_recipe_t *p = &x->recipes[k], *q = &y->recipes[k];
      if (p->id != q->id || strcmp(p->name, q->name) || p->dose != q->dose || p->yield != q->yield ||
          p->grind != q->grind || p->time != q->time) {
        return false;
      }
    }
  }
  return true;
}

static local_beans_t lb, copy;
static uint8_t file[LOCAL_FILE_MAX];

int main() {
  local_beans_init(&lb);
  int32_t bag = 0, other = 0, rid = 0, rid2 = 0;

  // bags
  expect("a bag is added", local_beans_add_bag(&lb, "  Röstwerk ", "Ethiopia Guji", &bag) == NULL, 1);
  expect("its id is the first", bag, 1);
  expect_text("the roaster is trimmed", lb.bags[0].roaster, "Röstwerk");
  expect("a bag needs a name", local_beans_add_bag(&lb, "Röstwerk", "   ", NULL) != NULL, 1);
  expect("the roaster may be empty", local_beans_add_bag(&lb, "", "House Blend", &other) == NULL, 1);
  expect("ids aren't reused", other, 2);
  char long_name[80];
  memset(long_name, 'a', 64);
  long_name[64] = '\0';
  expect("a 64-byte name is too long", local_beans_add_bag(&lb, "", long_name, NULL) != NULL, 1);
  long_name[63] = '\0';
  expect("a 63-byte name fits", local_beans_rename_bag(&lb, other, "", long_name) == NULL, 1);
  expect("a control character is refused", local_beans_add_bag(&lb, "", "Tab\there", NULL) != NULL, 1);
  expect("broken UTF-8 is refused", local_beans_add_bag(&lb, "", "\xC3(", NULL) != NULL, 1);
  expect("an overlong UTF-8 form is refused", local_beans_add_bag(&lb, "", "\xC0\xAF", NULL) != NULL, 1);
  // only what the display's text fonts draw: ASCII, Latin-1 and a few marks
  const char *const drawn[] = {"Café ÿ \u00A0°", "Single – Origin …", "“House” ’s → −"};
  for (const char *name : drawn) {
    expect(name, local_beans_rename_bag(&lb, other, "", name) == NULL, 1);
  }
  const char *const undrawn[] = {"Łódź", "Kaffee ☕", "Bean 😀", "soft\u00ADhyphen" /* Inter has none */,
                                 "日本", "del\x7F", "€ 5"};
  for (const char *name : undrawn) {
    expect(name, local_beans_add_bag(&lb, "", name, NULL) != NULL, 1);
    expect("as a roaster too", local_beans_add_bag(&lb, name, "x", NULL) != NULL, 1);
  }
  local_recipe_t undrawn_recipe = recipe("Espresso ☕", 18, 36, 12, 28);
  expect("a recipe's name too", local_beans_add_recipe(&lb, bag, &undrawn_recipe, NULL) != NULL, 1);
  expect_text("with the message", local_beans_add_bag(&lb, "", "☕", NULL),
              "The bean's name has characters the display can't take.");
  expect("a refused bag adds nothing", lb.count, 2);
  expect("renaming keeps the id", local_beans_rename_bag(&lb, other, "Roastery B", "Espresso Blend") == NULL, 1);
  expect_text("and changes the name", lb.bags[1].name, "Espresso Blend");
  expect("a refused rename changes nothing", local_beans_rename_bag(&lb, other, "", "") != NULL, 1);
  expect_text("the name stays", lb.bags[1].name, "Espresso Blend");
  expect("renaming an unknown bag fails", local_beans_rename_bag(&lb, 99, "", "x") != NULL, 1);

  // recipes
  local_recipe_t r = recipe(" Espresso Double ", 18.04f, 36, 12.5f, 28);
  expect("a recipe is added", local_beans_add_recipe(&lb, bag, &r, &rid) == NULL, 1);
  expect("its id comes after the bags'", rid, 3);
  expect_text("its name is trimmed", lb.bags[0].recipes[0].name, "Espresso Double");
  expect("the dose is rounded to tenths", lroundf(lb.bags[0].recipes[0].dose * 100), 1800);
  r = recipe("Ristretto", 18, 27, 10, 24);
  expect("a second recipe", local_beans_add_recipe(&lb, bag, &r, &rid2) == NULL, 1);
  r = recipe("Too little", 2.9f, 36, 12, 28);
  expect("a dose below 3 g is refused", local_beans_add_recipe(&lb, bag, &r, NULL) != NULL, 1);
  r = recipe("Too coarse", 18, 36, 100.5f, 28);
  expect("a grind above 100 is refused", local_beans_add_recipe(&lb, bag, &r, NULL) != NULL, 1);
  r = recipe("Too short", 18, 36, 12, 4);
  expect("a time below 5 s is refused", local_beans_add_recipe(&lb, bag, &r, NULL) != NULL, 1);
  r = recipe("", 18, 36, 12, 28);
  expect("a recipe needs a name", local_beans_add_recipe(&lb, bag, &r, NULL) != NULL, 1);
  r = recipe("V60", 15, 250, 30, 180);
  expect("a recipe for an unknown bag fails", local_beans_add_recipe(&lb, 42, &r, NULL) != NULL, 1);
  expect("refused recipes add nothing", lb.bags[0].recipe_count, 2);
  for (int i = 2; i < LOCAL_MAX_RECIPES; i++) local_beans_add_recipe(&lb, bag, &r, NULL);
  expect("the bag is full", lb.bags[0].recipe_count, LOCAL_MAX_RECIPES);
  expect("one more recipe is refused", local_beans_add_recipe(&lb, bag, &r, NULL) != NULL, 1);

  expect("the editor sets the values", local_beans_set_values(&lb, rid, 18.5f, 40, 13, 30) == NULL, 1);
  expect("the yield is set", lroundf(lb.bags[0].recipes[0].yield), 40);
  expect("values out of range are refused", local_beans_set_values(&lb, rid, 18.5f, 40, -1, 30) != NULL, 1);
  expect("and change nothing", lroundf(lb.bags[0].recipes[0].grind), 13);
  r = recipe("Lungo", 18, 54, 15, 35);
  expect("a recipe is changed", local_beans_update_recipe(&lb, rid2, &r) == NULL, 1);
  expect_text("with its new name", lb.bags[0].recipes[1].name, "Lungo");
  expect("and keeps its id", lb.bags[0].recipes[1].id, rid2);
  int at = -1;
  expect("a recipe is found in its bag", local_beans_find_recipe(&lb, rid2, &at), 0);
  expect("at its place", at, 1);
  expect("a bag's id isn't a recipe", local_beans_find_recipe(&lb, bag, NULL), -1);
  expect("a recipe is deleted", local_beans_delete_recipe(&lb, rid) == NULL, 1);
  expect("the next one moves up", lb.bags[0].recipes[0].id, rid2);
  expect("deleting it again fails", local_beans_delete_recipe(&lb, rid) != NULL, 1);

  // numbers from forms
  float v = 0;
  expect("18.5 is a number", local_beans_parse_number("18.5", &v), 1);
  expect("and reads as 18.5", lroundf(v * 10), 185);
  expect("a comma works as the point", (local_beans_parse_number("18,5", &v), lroundf(v * 10)), 185);
  expect("an empty field isn't a number", local_beans_parse_number("", &v), 0);
  expect("words aren't numbers", local_beans_parse_number("nan", &v), 0);
  expect("exponents aren't taken", local_beans_parse_number("1e3", &v), 0);
  expect("two points aren't a number", local_beans_parse_number("1.2.3", &v), 0);

  // the file
  size_t n = local_beans_encode(&lb, file, sizeof(file));
  expect("the file is written", n > 0, 1);
  expect("and read back", local_beans_decode(&copy, file, n), 1);
  expect("with the same bags", copy.count, lb.count);
  expect("the same next id", copy.next_id, lb.next_id);
  expect("and the same contents", same(&copy, &lb), 1);
  file[n / 2] ^= 0x40;
  expect("a damaged file is refused", local_beans_decode(&copy, file, n), 0);
  expect("and leaves no bags", copy.count, 0);
  file[n / 2] ^= 0x40;
  expect("a cut-off file is refused", local_beans_decode(&copy, file, n - 1), 0);
  expect("a too small buffer writes nothing", local_beans_encode(&lb, file, 20), 0);

  // the biggest file still fits
  local_beans_t full;
  local_beans_init(&full);
  char name[64];
  for (int b = 0; b < LOCAL_MAX_BAGS; b++) {
    memset(name, 'n', 63);
    name[63] = '\0';
    char roaster[48];
    memset(roaster, 'r', 47);
    roaster[47] = '\0';
    int32_t id;
    local_beans_add_bag(&full, roaster, name, &id);
    for (int i = 0; i < LOCAL_MAX_RECIPES; i++) {
      local_recipe_t big = recipe("", 60, 1000, 100, 600);
      memset(big.name, 'x', 39);
      local_beans_add_recipe(&full, id, &big, NULL);
    }
  }
  expect("twelve full bags", full.count, LOCAL_MAX_BAGS);
  expect("one more bag is refused", local_beans_add_bag(&full, "", "One more", NULL) != NULL, 1);
  n = local_beans_encode(&full, file, sizeof(file));
  expect("the fullest file fits LOCAL_FILE_MAX", n > 0 && n <= LOCAL_FILE_MAX, 1);
  expect("and reads back", local_beans_decode(&copy, file, n), 1);

  expect("deleting a bag", local_beans_delete_bag(&lb, bag) == NULL, 1);
  expect("leaves the other", lb.count, 1);
  expect("moved to the front", lb.bags[0].id, other);
  expect("deleting it again fails", local_beans_delete_bag(&lb, bag) != NULL, 1);

  // JSON strings
  char json[32];
  expect("JSON length", local_beans_json_string(json, sizeof(json), "a\"b\\c\n"), 15);
  expect_text("quotes, backslashes and control characters escaped", json, "\"a\\\"b\\\\c\\u000a\"");
  expect_text("UTF-8 stays as it is", (local_beans_json_string(json, sizeof(json), "Rö"), json), "\"Rö\"");
  expect("a short buffer reports the length needed", local_beans_json_string(json, 4, "abcdef"), 8);
  expect_text("and holds what fits", json, "\"ab");

  printf("\n%s\n", failures ? "FAILED" : "all passed");
  return failures ? 1 : 0;
}
