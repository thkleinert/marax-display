// Renders the display's screens with sample data into PNG files, without a display:
// LVGL draws into a frame in memory, which is written out with LVGL's own lodepng.
//
//   make -C sim         builds and renders into sim/out/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"
#include "libs/lodepng/lodepng.h"

#include "local_beans.h" // the limits of the beans stored on the display
#include "ui/ui.h"
#include "ui/ui_theme.h"

static uint8_t frame[UI_WIDTH * UI_HEIGHT * 4];
static uint32_t now_ms;

static uint32_t tick(void) {
  return now_ms;
}

static void flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
  int32_t w = lv_area_get_width(area);
  for (int32_t y = area->y1; y <= area->y2; y++) {
    memcpy(&frame[(y * UI_WIDTH + area->x1) * 4], &px_map[(y - area->y1) * w * 4], (size_t)w * 4);
  }
  lv_display_flush_ready(disp);
}

static int write_png(const char *dir, const char *name) {
  // XRGB8888 is B, G, R, X in memory, PNG wants R, G, B, A
  static uint8_t rgba[UI_WIDTH * UI_HEIGHT * 4];
  for (size_t i = 0; i < sizeof(rgba); i += 4) {
    rgba[i] = frame[i + 2];
    rgba[i + 1] = frame[i + 1];
    rgba[i + 2] = frame[i];
    rgba[i + 3] = 0xFF;
  }
  char path[512];
  snprintf(path, sizeof(path), "%s/%s.png", dir, name);
  // encoded in memory: lodepng's own file writing goes through LVGL's file system
  unsigned char *png = NULL;
  size_t png_size = 0;
  unsigned err = lodepng_encode32(&png, &png_size, rgba, UI_WIDTH, UI_HEIGHT);
  if (err) {
    fprintf(stderr, "%s: %s\n", path, lodepng_error_text(err));
    return 1;
  }
  FILE *file = fopen(path, "wb");
  int failed = !file || fwrite(png, 1, png_size, file) != png_size;
  if (file) failed |= fclose(file) != 0;
  lv_free(png);
  if (failed) {
    perror(path);
    return 1;
  }
  printf("  %s\n", path);
  return 0;
}

// a finger on the touch panel: tap() presses and releases at a point
static lv_indev_t *touch;
static lv_point_t touch_at;
static bool touch_down;

static void touch_read(lv_indev_t *indev, lv_indev_data_t *data) {
  data->point = touch_at;
  data->state = touch_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void tap(int32_t x, int32_t y) {
  touch_at.x = x;
  touch_at.y = y;
  touch_down = true;
  now_ms += 50;
  lv_indev_read(touch);
  touch_down = false;
  now_ms += 50;
  lv_indev_read(touch);
}

static const char *nav_names[] = {"picker", "editor", "back", "wake", "scan"};
static const char *scan_actions[] = {"take", "add", "retake", "cancel"};

static void picked(uint8_t index) {
  printf("    bean picked: %u\n", (unsigned)index);
}

static void scan_action(ui_scan_action_t action) {
  printf("    scan tap: %s\n", scan_actions[action]);
}

static const char *widget_names[] = {"bean", "shots", "clock"};

static void widget_asked(ui_widget_id_t next) {
  printf("    swipe asks for widget: %s\n", widget_names[next]);
}

/** A finger dragged across the screen in a few steps, as a swipe. */
static void swipe(int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
  touch_down = true;
  for (int i = 0; i <= 6; i++) {
    touch_at.x = x0 + (x1 - x0) * i / 6;
    touch_at.y = y0 + (y1 - y0) * i / 6;
    now_ms += 20;
    lv_indev_read(touch);
  }
  touch_down = false;
  now_ms += 20;
  lv_indev_read(touch);
}

static void nav(ui_nav_t target) {
  printf("    tap asks for: %s\n", nav_names[target]);
}

static void save(const ui_recipe_t *edited) {
  printf("    save asked for: %s, grind %.1f, yield %.1f\n", edited->name, (double)edited->grind,
         (double)edited->yield);
}

static void render(void) {
  now_ms += 1000; // lets timers and animations settle
  lv_timer_handler();
  lv_refr_now(NULL);
}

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
  // the Open Beans defaults: espresso templates up to 60 s, filter ones longer
  bool filter = time > 90;
  snprintf(r->style, sizeof(r->style), "%s", filter ? "Filter" : "Espresso");
  r->dose_limits = filter ? limits(8, 40, 0.5f) : limits(5, 25, 0.1f);
  r->yield_limits = filter ? limits(100, 600, 5) : limits(10, 80, 0.5f);
  r->grind_limits = limits(0, 40, 1);
  r->time_limits = filter ? limits(60, 420, 5) : limits(10, 60, 1);
}

// a cold start: fast at first, flattening towards the brew range, like the recorded ones
static void warmup_curve(ui_model_t *m, uint32_t elapsed, uint32_t total) {
  m->warmup_elapsed = elapsed;
  m->warmup_total = total;
  m->warmup_sample_interval = 15;
  m->warmup_sample_count = 0;
  for (uint32_t t = 0; t <= elapsed && m->warmup_sample_count < UI_WARMUP_SAMPLES; t += 15) {
    float x = (float)t / (float)total;
    m->warmup_samples[m->warmup_sample_count++] = (uint8_t)(24 + 70 * (1 - (1 - x) * (1 - x) * (1 - x)) + 0.5f);
  }
  m->hx_temp = m->warmup_samples[m->warmup_sample_count - 1];
}

static void shots(ui_model_t *m, const uint8_t *s, uint8_t n) {
  memcpy(m->recent_shots, s, n);
  m->recent_count = n;
}

static ui_model_t ready_model(void) {
  ui_model_t m = {0};
  m.status = UI_STATUS_READY;
  m.heating = true;
  m.hx_temp = 93;
  m.steam_temp = 124;
  m.brew_min = 93;
  m.brew_max = 94;
  m.last_shot = 28;
  m.shot_count = 5437;
  m.shots_today = 3;
  m.hour = 7;
  m.minute = 42;
  m.year = 2026;
  m.month = 12;
  m.day = 7;
  m.weekday = 1;
  m.wifi = true;
  m.source = UI_BEANS_OPEN_BEANS;
  m.beans = true;
  snprintf(m.web_address, sizeof(m.web_address), "marax-display.local");
  m.has_bean = true;
  snprintf(m.bean.brand, sizeof(m.bean.brand), "Roastery A");
  snprintf(m.bean.name, sizeof(m.bean.name), "Ethiopia Guji Natural");
  m.bean.bag_color = 0xB5643C;
  add_recipe(&m.bean, "Espresso Small", 9.0f, 20, 11, 26);
  add_recipe(&m.bean, "Espresso Double", 18.0f, 36, 12, 28);
  add_recipe(&m.bean, "Long Black", 18.0f, 54, 15, 35);
  m.recipe = 1;
  return m;
}

/** The same bean stored on the display: no photo, no style, the display's own steps. */
static ui_model_t local_model(void) {
  ui_model_t m = ready_model();
  m.source = UI_BEANS_LOCAL;
  memset(&m.bean, 0, sizeof(m.bean));
  snprintf(m.bean.brand, sizeof(m.bean.brand), "Roastery A");
  snprintf(m.bean.name, sizeof(m.bean.name), "Ethiopia Guji Natural");
  m.bean.bag_color = 0x3F5E4A;
  add_recipe(&m.bean, "Espresso Small", 9.0f, 20, 11, 26);
  add_recipe(&m.bean, "Espresso Double", 18.0f, 36, 12.5f, 28);
  for (int i = 0; i < m.bean.recipe_count; i++) {
    ui_recipe_t *r = &m.bean.recipes[i];
    r->style[0] = '\0';
    r->dose_limits = limits(LOCAL_DOSE_MIN, LOCAL_DOSE_MAX, LOCAL_DOSE_STEP);
    r->yield_limits = limits(LOCAL_YIELD_MIN, LOCAL_YIELD_MAX, LOCAL_YIELD_STEP);
    r->grind_limits = limits(LOCAL_GRIND_MIN, LOCAL_GRIND_MAX, LOCAL_GRIND_STEP);
    r->time_limits = limits(LOCAL_TIME_MIN, LOCAL_TIME_MAX, LOCAL_TIME_STEP);
  }
  m.recipe = 1;
  return m;
}

/** A square RGB565 stand-in for a bag photo, 240 px like the display's thumbnails: a
 * bag in the given colour on a light table, with a folded top, a label and a valve, so
 * the cover crop and the corners show. Each colour is drawn once. */
static const lv_image_dsc_t *test_photo(uint32_t color) {
  enum { SIZE = 240, MAX = 8 };
  static uint16_t pixels[MAX][SIZE * SIZE];
  static lv_image_dsc_t dscs[MAX];
  static uint32_t colors[MAX];
  static int count;
  for (int i = 0; i < count; i++) {
    if (colors[i] == color) return &dscs[i];
  }
  if (count == MAX) return &dscs[0];
  int n = count++;
  colors[n] = color;
  int br = (color >> 16) & 0xFF, bg = (color >> 8) & 0xFF, bb = color & 0xFF;
  for (int y = 0; y < SIZE; y++) {
    for (int x = 0; x < SIZE; x++) {
      // the table: warm and light, a little darker towards the bottom
      int r = 226 - y / 12, g = 219 - y / 12, b = 206 - y / 12;
      bool bag = x >= 58 && x < 182 && y >= 26 && y < 232;
      if (bag) {
        // lit from the left: lighter on the left edge, darker on the right
        int shade = 18 - (x - 58) * 36 / 124;
        bool fold = y < 52;
        bool label = x >= 78 && x < 162 && y >= 104 && y < 188;
        bool valve = (x - 120) * (x - 120) + (y - 78) * (y - 78) < 64;
        if (label) {
          bool line1 = x >= 90 && x < 150 && y >= 122 && y < 132;
          bool line2 = x >= 98 && x < 142 && y >= 142 && y < 148;
          bool line3 = x >= 104 && x < 136 && y >= 160 && y < 165;
          r = 240, g = 234, b = 220;
          if (line1) r = g = b = 60;
          if (line2 || line3) r = br, g = bg, b = bb;
        } else if (valve) {
          r = br * 6 / 10, g = bg * 6 / 10, b = bb * 6 / 10;
        } else {
          int k = fold ? 75 : 100;
          r = br * k / 100 + shade, g = bg * k / 100 + shade, b = bb * k / 100 + shade;
        }
      } else if (x >= 182 && x < 196 && y >= 40 && y < 232) {
        r -= 30, g -= 30, b -= 30; // the bag's shadow
      }
      r = r < 0 ? 0 : r > 255 ? 255 : r;
      g = g < 0 ? 0 : g > 255 ? 255 : g;
      b = b < 0 ? 0 : b > 255 ? 255 : b;
      pixels[n][y * SIZE + x] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
    }
  }
  lv_image_dsc_t *dsc = &dscs[n];
  dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
  dsc->header.cf = LV_COLOR_FORMAT_RGB565;
  dsc->header.w = SIZE;
  dsc->header.h = SIZE;
  dsc->header.stride = SIZE * 2;
  dsc->data_size = sizeof(pixels[n]);
  dsc->data = (const uint8_t *)pixels[n];
  return dsc;
}

/** A stand-in for the camera's picture: a kraft bag with a label held up in a kitchen,
 * portrait like the live picture; dim and a little noisy like the sensor indoors. */
static const lv_image_dsc_t *test_camera(void) {
  enum { W = UI_SCAN_IMAGE_WIDTH, H = UI_SCAN_IMAGE_HEIGHT };
  static uint16_t pixels[W * H];
  static lv_image_dsc_t dsc;
  if (dsc.data) return &dsc;
  uint32_t seed = 12345;
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      // the wall behind: warm grey, lighter towards the top left where the lamp is
      int r = 150 - (x + y) / 8, g = 138 - (x + y) / 8, b = 118 - (x + y) / 8;
      if (y > 360) r -= 40, g -= 40, b -= 40; // the counter
      // the bag, a little tilted: its left edge moves with y
      int left = 40 + y / 24, right = 206 + y / 30;
      bool bag = x >= left && x < right && y >= 70 && y < 400;
      if (bag) {
        int shade = 20 - (x - left) * 40 / (right - left);
        r = 176 + shade, g = 140 + shade, b = 98 + shade; // kraft paper
        if (y < 104) r -= 30, g -= 30, b -= 30;          // the rolled top
        bool label = x >= left + 26 && x < right - 26 && y >= 170 && y < 318;
        if (label) {
          r = 236, g = 230, b = 214;
          bool line1 = x >= left + 44 && x < right - 44 && y >= 196 && y < 214;
          bool line2 = x >= left + 54 && x < right - 54 && y >= 232 && y < 242;
          bool line3 = x >= left + 64 && x < right - 64 && y >= 256 && y < 264;
          if (line1) r = g = b = 40;
          if (line2 || line3) r = 150, g = 70, b = 50;
        }
      }
      // fingers at the bag's lower left edge
      int fx = x - (left - 6), fy = y - 330;
      if (fx * fx / 4 + fy * fy / 9 < 220) r = 214, g = 160, b = 130;
      seed = seed * 1103515245 + 12345;
      int noise = (int)((seed >> 16) % 13) - 6;
      r += noise, g += noise, b += noise;
      r = r < 0 ? 0 : r > 255 ? 255 : r;
      g = g < 0 ? 0 : g > 255 ? 255 : g;
      b = b < 0 ? 0 : b > 255 ? 255 : b;
      pixels[y * W + x] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
    }
  }
  dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
  dsc.header.cf = LV_COLOR_FORMAT_RGB565;
  dsc.header.w = W;
  dsc.header.h = H;
  dsc.header.stride = W * 2;
  dsc.data_size = sizeof(pixels);
  dsc.data = (const uint8_t *)pixels;
  return &dsc;
}

int main(int argc, char **argv) {
  const char *out = argc > 1 ? argv[1] : "out";

  lv_init();
  lv_tick_set_cb(tick);
  lv_display_t *disp = lv_display_create(UI_WIDTH, UI_HEIGHT);
  static uint8_t buf[UI_WIDTH * UI_HEIGHT * 4];
  lv_display_set_buffers(disp, buf, NULL, sizeof(buf), LV_DISPLAY_RENDER_MODE_FULL);
  lv_display_set_flush_cb(disp, flush);

  touch = lv_indev_create();
  lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(touch, touch_read);

  ui_init();
  ui_set_nav_cb(nav);
  ui_set_save_cb(save);
  ui_set_scan_cb(scan_action);
  ui_set_bean_cb(picked);
  ui_set_widget_cb(widget_asked);
  int failed = 0;

  ui_model_t m = ready_model();
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready");

  // one recipe, a long name and a filter time in minutes
  m = ready_model();
  memset(&m.bean, 0, sizeof(m.bean));
  snprintf(m.bean.brand, sizeof(m.bean.brand), "Rösterei Übersee");
  snprintf(m.bean.name, sizeof(m.bean.name), "Kenya Kiambu AA Peaberry Washed");
  m.bean.bag_color = 0x4F6A8F;
  add_recipe(&m.bean, "V60", 15.0f, 250, 30, 180);
  m.recipe = 0;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-one-recipe");

  // many recipes scroll sideways, the selected one is scrolled into view
  m = ready_model();
  add_recipe(&m.bean, "Ristretto", 18.0f, 27, 10, 24);
  add_recipe(&m.bean, "Cappuccino Base", 18.5f, 40.5f, 13, 30);
  m.recipe = 4;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-many-recipes");

  // no bean picked yet, machine still heating, no clock yet
  m = ready_model();
  m.has_bean = false;
  m.status = UI_STATUS_HEATING;
  m.hx_temp = 89;
  m.hour = -1;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-no-bean");

  // a bean picked that has no recipe yet
  m = ready_model();
  m.bean.recipe_count = 0;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-no-recipe");

  // without Open Beans and no beans stored on the display yet: no bean card, where to
  // add them instead; a tap there does nothing
  m = local_model();
  m.beans = false;
  m.has_bean = false;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-no-beans");
  tap(600, 135);
  tap(200, 200);
  printf("    (expected: nothing)\n");
  // the Bean widget hides its slot: a swipe where it would be still steps on, one on the
  // temperature doesn't
  swipe(700, 300, 560, 300);
  swipe(560, 135, 700, 135);
  swipe(300, 300, 160, 300);
  printf("    (expected: shots, clock)\n");
  // settling on the card of the whole width: no corner over the temperature, the same swipes
  m.status = UI_STATUS_COOLING;
  m.hx_temp = 98;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "settling-no-beans");
  swipe(700, 300, 560, 300);
  swipe(300, 300, 160, 300);
  printf("    (expected: shots)\n");

  // beans stored on the display: no photo, the bag's colour instead
  m = local_model();
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-local");
  tap(600, 135);
  printf("    (expected: picker)\n");
  m.has_bean = false;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-local-no-bean");
  m = local_model();
  m.bean.recipe_count = 0;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-local-no-recipe");

  // warm-up, 11:20 into a learned 24 min cold start
  m = ready_model();
  m.status = UI_STATUS_HEATING;
  m.steam_temp = 118;
  warmup_curve(&m, 680, 1440);
  ui_show_warmup(&m);
  render();
  failed |= write_png(out, "warmup");

  // the very first start: no cold start measured, no machine data yet
  m = ready_model();
  m.status = UI_STATUS_NO_DATA;
  m.brew_min = m.brew_max = 0;
  m.warmup_elapsed = 15;
  ui_show_warmup(&m);
  render();
  failed |= write_png(out, "warmup-first");

  // out of the brew range once warm: settling on the coffee card, both ways
  m = ready_model();
  m.bean.photo = test_photo(m.bean.bag_color);
  m.status = UI_STATUS_COOLING;
  m.hx_temp = 98;
  m.minute = 46;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "settling");
  m.hx_temp = 91; // below the range, finding back after a shot
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "settling-below");
  // in the range, just after a flush: settling, steam still below its minimum
  m = ready_model();
  m.bean.photo = test_photo(m.bean.bag_color);
  m.status = UI_STATUS_COOLING;
  m.hx_temp = 93;
  m.steam_temp = 114;
  m.steam_min = 120;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-settling");
  // the flush FLUSH FIRST asked for: preparing until coffee and steam are both ready
  m.status = UI_STATUS_PREPARING;
  m.hx_temp = 92;
  m.steam_temp = 116;
  m.heating = true;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "preparing");
  m.hx_temp = 93; // the coffee is there, steam still on its way
  m.steam_temp = 118;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "preparing-steam");
  m.hx_temp = 92; // steam there, the coffee still below the range
  m.steam_temp = 121;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "preparing-coffee");

  // the water tank ran dry: the machine stopped heating
  m = ready_model();
  m.bean.photo = test_photo(m.bean.bag_color);
  m.status = UI_STATUS_NO_WATER;
  m.hx_temp = 91;
  m.steam_temp = 117;
  m.heating = false;
  ui_show_no_water(&m);
  render();
  failed |= write_png(out, "no-water");

  // brewing with the recipe's zone, and without a bean past the default zone
  m = ready_model();
  m.hx_temp = 92;
  m.steam_temp = 121;
  m.brew_ms = 21400;
  ui_show_brewing(&m);
  render();
  failed |= write_png(out, "brewing");
  m.brew_ms = 9300; // one digit: the time stays where two digits put it
  ui_show_brewing(&m);
  render();
  failed |= write_png(out, "brewing-early");
  m.has_bean = false;
  m.brew_ms = 37200;
  ui_show_brewing(&m);
  render();
  failed |= write_png(out, "brewing-no-bean");
  m.has_bean = true;
  m.bean.recipe_count = 0;
  ui_show_brewing(&m);
  render();
  failed |= write_png(out, "brewing-no-recipe");
  m.beans = m.has_bean = false;
  m.brew_ms = 27800;
  ui_show_brewing(&m);
  render();
  failed |= write_png(out, "brewing-no-beans");

  // shot done: too slow with a suggestion, on target, too fast
  static const uint8_t earlier[] = {27, 29, 33, 26, 28};
  m = ready_model();
  m.shot_number = 5438;
  m.minute = 49;
  m.hold_left = 60;
  shots(&m, earlier, 5);
  m.recent_shots[m.recent_count++] = 33;
  m.brew_ms = 33100;
  ui_show_shot_done(&m);
  render();
  failed |= write_png(out, "shot-slow");
  m.recent_shots[5] = 28;
  m.brew_ms = 28600;
  ui_show_shot_done(&m);
  render();
  failed |= write_png(out, "shot-on-target");
  m.recent_shots[5] = 22;
  m.brew_ms = 22400;
  ui_show_shot_done(&m);
  render();
  failed |= write_png(out, "shot-fast");

  // bean picker: the open bags, the second one picked
  static ui_bean_t beans[4];
  memset(beans, 0, sizeof(beans));
  beans[0] = ready_model().bean;
  snprintf(beans[0].brand, sizeof(beans[0].brand), "Röstwerk");
  snprintf(beans[0].name, sizeof(beans[0].name), "Brazil Cerrado Pulped Natural");
  beans[0].bag_color = 0x3F5E4A;
  beans[1] = ready_model().bean;
  snprintf(beans[2].brand, sizeof(beans[2].brand), "Rösterei Übersee");
  snprintf(beans[2].name, sizeof(beans[2].name), "Kenya Kiambu AA Washed, Light Roast for Filter");
  beans[2].bag_color = 0x2F4A6B;
  add_recipe(&beans[2], "V60", 15.0f, 250, 30, 180);
  snprintf(beans[3].brand, sizeof(beans[3].brand), "Roastery B");
  snprintf(beans[3].name, sizeof(beans[3].name), "House Blend");
  beans[3].bag_color = 0x6B4A2F;
  add_recipe(&beans[3], "Espresso", 18.0f, 38, 14, 29);
  add_recipe(&beans[3], "Filter Batch", 30.0f, 500, 28, 240);
  ui_model_t ob = ready_model();
  ui_show_picker(&ob, beans, 4, 1, "Synced 2 min ago");
  render();
  failed |= write_png(out, "picker");
  ui_show_picker(&ob, beans, 0, -1, "Synced just now");
  render();
  failed |= write_png(out, "picker-empty");

  // the beans stored on the display: no sync line, no scan card at the end, recipes
  // without a style
  ui_model_t local = local_model();
  static ui_bean_t local_beans[4];
  memcpy(local_beans, beans, sizeof(local_beans));
  for (int b = 0; b < 4; b++) {
    for (int i = 0; i < local_beans[b].recipe_count; i++) local_beans[b].recipes[i].style[0] = '\0';
  }
  ui_show_picker(&local, local_beans, 4, 1, "");
  render();
  failed |= write_png(out, "picker-local");
  lv_obj_update_layout(lv_screen_active());
  lv_obj_scroll_to_x(lv_obj_get_child(lv_screen_active(), 1), 2000, LV_ANIM_OFF);
  render();
  failed |= write_png(out, "picker-local-end");
  tap(700, 240);
  printf("    (expected: bean 3, no scan)\n");
  ui_show_picker(&local, local_beans, 0, -1, "");
  render();
  failed |= write_png(out, "picker-local-empty");

  // bag photos once loaded: a stand-in photo on three bags and the Ready screen; the
  // fourth has none, as when its photo failed
  for (int i = 0; i < 3; i++) beans[i].photo = test_photo(beans[i].bag_color);
  ui_show_picker(&ob, beans, 4, 1, "Synced just now");
  render();
  failed |= write_png(out, "picker-photos");
  m = ready_model();
  m.bean.photo = test_photo(m.bean.bag_color);
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-photo");
  tap(515, 125); // the bag photo
  tap(600, 135); // the name
  tap(600, 240); // a recipe value: nothing
  tap(620, 416); // Adjust recipe
  tap(200, 200); // the temperature: nothing
  swipe(300, 300, 160, 300); // on the coffee card, beside the widget: nothing
  printf("    (expected: picker, picker, editor)\n");

  // recipe editor, untouched and after a few taps on + (yield twice, grind once)
  m = ready_model();
  ui_show_editor(&m);
  render();
  failed |= write_png(out, "editor");
  tap(728, 180); // OUT +
  tap(728, 180);
  tap(346, 338); // GRIND +
  render();
  failed |= write_png(out, "editor-changed");
  ui_editor_set_state(UI_SAVE_FAILED);
  render();
  failed |= write_png(out, "editor-failed");
  ui_editor_set_state(UI_SAVE_IDLE);
  tap(690, 448); // Save: busy at once, a second tap doesn't save again
  tap(690, 448);
  render();
  failed |= write_png(out, "editor-saving");
  ui_editor_set_state(UI_SAVE_IDLE); // saved
  render();
  failed |= write_png(out, "editor-saved");
  tap(30, 40); // back
  printf("    (expected: back)\n");

  // a recipe stored on the display, in the display's own steps, after a few taps
  m = local_model();
  ui_show_editor(&m);
  tap(728, 180); // OUT +
  tap(346, 338); // GRIND +
  render();
  failed |= write_png(out, "editor-local");
  ui_editor_set_state(UI_SAVE_FAILED);
  render();
  failed |= write_png(out, "editor-local-failed");
  tap(30, 40); // back

  // a recipe without a template: no limits, so the values can't be stepped
  m = ready_model();
  memset(&m.bean.recipes[1].dose_limits, 0, 4 * sizeof(ui_limits_t));
  m.bean.recipes[1].style[0] = '\0';
  m.bean.recipes[1].grind = 12.5f;
  ui_show_editor(&m);
  tap(346, 180); // IN +, ignored
  render();
  failed |= write_png(out, "editor-no-template");

  // the picker scrolled to its end: the card that starts a scan
  ui_show_picker(&ob, beans, 4, 1, "Synced just now");
  lv_obj_update_layout(lv_screen_active());
  lv_obj_scroll_to_x(lv_obj_get_child(lv_screen_active(), 1), 2000, LV_ANIM_OFF);
  render();
  failed |= write_png(out, "picker-scan");
  tap(700, 240);
  tap(700, 350);
  printf("    (expected: scan twice)\n");
  ui_show_picker(&ob, beans, 4, 1, "Synced just now");
  render();
  tap(380, 200); // on a bag's photo
  tap(380, 350); // on its name
  printf("    (expected: bean 1 twice)\n");

  // scanning a bag: the camera starting, the live picture, reading, the result, errors
  ui_scan_t scan = {.state = UI_SCAN_STARTING};
  ui_show_scan(&scan);
  render();
  failed |= write_png(out, "scan-starting");
  scan.state = UI_SCAN_PREVIEW;
  scan.image = test_camera();
  ui_show_scan(&scan);
  render();
  failed |= write_png(out, "scan-preview");
  tap(600, 428); // Take photo: shows "taking" at once, a second tap does nothing
  tap(600, 428);
  render();
  failed |= write_png(out, "scan-taking");
  scan.state = UI_SCAN_READING;
  scan.elapsed = 42;
  ui_show_scan(&scan);
  render();
  failed |= write_png(out, "scan-reading");
  scan.state = UI_SCAN_RESULT;
  snprintf(scan.brand, sizeof(scan.brand), "Röstwerk");
  snprintf(scan.name, sizeof(scan.name), "Ethiopia Guji Natural");
  scan.shop_photo = true;
  ui_show_scan(&scan);
  render();
  failed |= write_png(out, "scan-result");
  snprintf(scan.brand, sizeof(scan.brand), "Rösterei Übersee");
  snprintf(scan.name, sizeof(scan.name), "Kenya Kiambu AA Peaberry Washed, Light Roast for Filter");
  scan.shop_photo = false;
  snprintf(scan.message, sizeof(scan.message), "Couldn't reach Open Beans, try again.");
  ui_show_scan(&scan);
  render();
  failed |= write_png(out, "scan-result-long");
  tap(680, 428); // Add bag
  render();
  failed |= write_png(out, "scan-adding");
  scan.state = UI_SCAN_ERROR;
  scan.message[0] = '\0';
  snprintf(scan.title, sizeof(scan.title), "Scanning isn't set up");
  snprintf(scan.message, sizeof(scan.message),
           "Open Beans doesn't scan bags for the display yet. It needs the display scan update and an "
           "Anthropic API key.");
  ui_show_scan(&scan);
  render();
  failed |= write_png(out, "scan-off");
  snprintf(scan.title, sizeof(scan.title), "Couldn't read the label");
  snprintf(scan.message, sizeof(scan.message),
           "Hold the label flat towards the screen, a little further away, and try again.");
  ui_show_scan(&scan);
  render();
  failed |= write_png(out, "scan-unreadable");
  scan.image = NULL;
  snprintf(scan.title, sizeof(scan.title), "The camera didn't start");
  snprintf(scan.message, sizeof(scan.message), "failed at sensor init: ESP_ERR_TIMEOUT");
  ui_show_scan(&scan);
  render();
  failed |= write_png(out, "scan-camera-failed");

  // screensaver
  m = ready_model();
  m.hour = 21;
  m.minute = 17;
  ui_show_screensaver(&m);
  render();
  failed |= write_png(out, "screensaver");

  // the other widgets on Ready: the shots, the clock, each also before the clock is known
  static const uint8_t morning[] = {29, 27, 31, 28, 26, 28};
  m = ready_model();
  m.widget = UI_WIDGET_SHOTS;
  shots(&m, morning, 6);
  m.shots_today = 6;
  m.shots_since_start = 6;
  m.last_shot_ago = 12 * 60 + 5;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-shots");
  swipe(700, 300, 560, 300);
  swipe(560, 300, 700, 300);
  printf("    (expected: clock, bean)\n");
  tap(600, 300);
  printf("    (expected: nothing)\n");
  m.hour = -1;
  m.shots_today = 0;
  m.recent_count = 0;
  m.shots_since_start = 0;
  m.last_shot_ago = -1;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-shots-no-clock");
  // many shots: up to four digits the unit fits beside the count, with five it joins the
  // caption, with the clock and without
  m.shots_since_start = 123;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-shots-123");
  m.shots_since_start = 1234;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-shots-1234");
  m.shots_since_start = 12345;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-shots-12345");
  m.hour = 7;
  m.shots_today = 12345;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-shots-12345-today");
  // no beans at all: the shots widget, the default zone on its chart
  m = local_model();
  m.beans = m.has_bean = false;
  m.widget = UI_WIDGET_SHOTS;
  shots(&m, morning, 2);
  m.shots_today = 2;
  m.shots_since_start = 2;
  m.last_shot_ago = 3 * 3600;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-shots-no-beans");
  swipe(560, 300, 700, 300);
  printf("    (expected: bean)\n");
  m = ready_model();
  m.widget = UI_WIDGET_CLOCK;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-clock");
  swipe(700, 300, 560, 300);
  printf("    (expected: bean)\n");
  m.hour = -1;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-clock-no-clock");
  // back to the bean card from another widget: as before
  m = ready_model();
  m.bean.photo = NULL;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-again");

  // a steam minimum set: coffee ready, steam not yet, then reached. Last, since each
  // scene moves the simulated time on, which would change the animations in later ones.
  m = ready_model();
  m.bean.photo = test_photo(m.bean.bag_color);
  m.status = UI_STATUS_FLUSH_FIRST;
  m.steam_temp = 112;
  m.steam_min = 120;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-flush");
  m.status = UI_STATUS_READY;
  m.steam_temp = 124;
  ui_show_ready(&m);
  render();
  failed |= write_png(out, "ready-steam-reached");

  return failed;
}
