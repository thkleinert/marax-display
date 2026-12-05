#include "demo.h"

#include <stdio.h>
#include <string.h>

#include "lvgl.h"
#include "machine_link.h"
#include "net.h"
#include "ui.h"

#define DEMO_BEANS 3

static ui_model_t model;
static ui_bean_t beans[DEMO_BEANS];
static int picked = 0;
static enum { ON_READY, ON_PICKER, ON_EDITOR } showing;

static ui_limits_t limits(float min, float max, float step) {
  ui_limits_t l = {min, max, step};
  return l;
}

static void add_recipe(ui_bean_t *b, const char *name, float dose, float yield, float grind, int time) {
  ui_recipe_t *r = &b->recipes[b->recipe_count++];
  snprintf(r->name, sizeof(r->name), "%s", name);
  r->dose = dose;
  r->yield = yield;
  r->grind = grind;
  r->time = time;
  bool filter = time > 90;
  snprintf(r->style, sizeof(r->style), "%s", filter ? "Filter" : "Espresso");
  r->dose_limits = filter ? limits(8, 40, 0.5f) : limits(5, 25, 0.1f);
  r->yield_limits = filter ? limits(100, 600, 5) : limits(10, 80, 0.5f);
  r->grind_limits = limits(0, 40, 1);
  r->time_limits = filter ? limits(60, 420, 5) : limits(10, 60, 1);
}

static void bean(ui_bean_t *b, const char *brand, const char *name, uint32_t color) {
  memset(b, 0, sizeof(*b));
  snprintf(b->brand, sizeof(b->brand), "%s", brand);
  snprintf(b->name, sizeof(b->name), "%s", name);
  b->bag_color = color;
}

static void show_ready(void) {
  model.bean = beans[picked];
  model.wifi = net_connected();
  showing = ON_READY;
  ui_show_ready(&model);
}

static void on_nav(ui_nav_t target) {
  switch (target) {
  case UI_NAV_PICKER:
    showing = ON_PICKER;
    ui_show_picker(beans, DEMO_BEANS, picked, "Sample beans, not from Open Beans yet");
    break;
  case UI_NAV_EDITOR:
    showing = ON_EDITOR;
    ui_show_editor(&model);
    break;
  default:
    show_ready();
    break;
  }
}

static void on_bean(uint8_t index) {
  picked = index;
  model.recipe = 0;
  show_ready();
}

static void on_recipe(uint8_t index) {
  model.recipe = index;
  show_ready();
}

static void on_grind(float grind) {
  beans[picked].recipes[model.recipe].grind = grind;
  show_ready();
}

static void on_save(const ui_recipe_t *edited) {
  beans[picked].recipes[model.recipe] = *edited; // kept on the board only, for now
  model.bean = beans[picked];
  ui_editor_set_state(UI_SAVE_IDLE);
}

// keeps the WiFi symbol current while the Ready screen is up, and once the machine is
// wired, its temperatures (the rest stays sample data)
static void refresh(lv_timer_t *timer) {
  int hx, steam;
  bool heating;
  bool changed = model.wifi != net_connected();
  if (machine_latest(&hx, &steam, &heating) &&
      (hx != model.hx_temp || steam != model.steam_temp || heating != model.heating)) {
    model.hx_temp = hx;
    model.steam_temp = steam;
    model.heating = heating;
    changed = true;
  }
  if (showing == ON_READY && changed) show_ready();
}

void demo_start(void) {
  bean(&beans[0], "Roastery A", "Ethiopia Guji Natural", 0xB5643C);
  add_recipe(&beans[0], "Espresso Small", 9.0f, 20, 11, 26);
  add_recipe(&beans[0], "Espresso Double", 18.0f, 36, 12, 28);
  add_recipe(&beans[0], "Long Black", 18.0f, 54, 15, 35);
  bean(&beans[1], "R\xC3\xB6stwerk", "Brazil Cerrado Pulped Natural", 0x3F5E4A);
  add_recipe(&beans[1], "Espresso", 18.0f, 38, 14, 29);
  bean(&beans[2], "R\xC3\xB6sterei \xC3\x9C" "bersee", "Kenya Kiambu AA Washed", 0x2F4A6B);
  add_recipe(&beans[2], "V60", 15.0f, 250, 30, 180);

  model.status = UI_STATUS_READY;
  model.heating = true;
  model.hx_temp = 93;
  model.steam_temp = 124;
  model.brew_min = 93;
  model.brew_max = 94;
  model.last_shot = 28;
  model.shot_count = 5437;
  model.shots_today = 3;
  model.hour = -1; // no clock until the time comes from the network
  model.has_bean = true;
  model.recipe = 1;

  ui_set_nav_cb(on_nav);
  ui_set_bean_cb(on_bean);
  ui_set_recipe_cb(on_recipe);
  ui_set_grind_cb(on_grind);
  ui_set_save_cb(on_save);
  show_ready();
  lv_timer_create(refresh, 1000, NULL);
}
