# MaraX Display Firmware

The firmware for the Guition JC4880P443C, on ESP-IDF 6.1 and LVGL 9. What it does,
the wiring, building and flashing are in the [main README](../README.md); this page has
the details of the board and the code.

## The Board

Guition JC4880P443C (`_I_W_Y`): ESP32-P4 (chip revision v3.2 on ours), 16 MB flash,
32 MB PSRAM, a 4.3" 480×800 ST7701S panel over MIPI-DSI, GT911 touch, and an ESP32-C6
for WiFi over SDIO. The panel is portrait; `main/display.c` turns the landscape screens
onto it (`DISPLAY_ROTATION`, 90 or 270).

| What | GPIO |
|---|---|
| LCD reset / backlight (PWM) | 5 / 23 |
| Touch I2C SDA / SCL (GT911 at 0x5D) | 7 / 8 |
| C6 over SDIO: CLK, CMD, D0–D3 / C6 reset | 18, 19, 14–17 / 54 |
| Machine serial, reed switch | header JP1, see below |

Of the three buttons on the side, only the right one of the pair reaches the P4 (BOOT,
GPIO35): a press steps the brightness through 100, 60 and 30 %, or wakes a dimmed or dark
display. The left one of the pair resets the board; the one on the camera side is the
battery charger's power key. The camera is an OV02C10 (id 0x5602 at I2C 0x36) on MIPI-CSI, 2 lanes RAW10,
running on its own 24 MHz oscillator. Espressif's released camera driver doesn't support it, so
`main/camera.c` sets it up itself with the register table from an unreleased version of
Espressif's `esp_cam_sensor`: `GET /camera.jpg`
(with the `X-OTA-Password` header) powers it up, exposes in software, takes one
1920×1080 still through the ISP and the JPEG encoder and stops it again; `/diag` shows the
last capture. Without Open Beans (beans stored on the display) the camera task isn't
started and `/camera.jpg` isn't served. The sensor sits turned
and mirrored against the screen; the firmware turns its pictures upright.

The scan screen runs the sensor at 5 frames a second instead of 15: each frame is written
to PSRAM whole (4 MB), so the camera adds about 21 MB/s next to the panel's refresh. The
CSI DMA fills two buffers in turn; each frame is shrunk to the 243×432 live picture in
software, which also measures it for the exposure and white balance, adjusted as it
runs. The photo is the next whole frame, upright, as a JPEG of about 450 KB. The camera
runs only while the scan screen shows its live picture, and stops on Cancel, after 2
minutes untouched, or when the pump starts.

### Wiring the Machine

The 2×13 header JP1 on the back: pin 1 is at the end above the two USB-C ports, the odd
pins form the row towards the middle of the board ([Guition's pin map](https://make.net.za/wp-content/uploads/2026/03/3ME3072_F.webp)).
Counted in columns from the USB-C end, both pins of columns 4–6 are free GPIOs, so each
wire goes to a column and works in either row; the firmware listens on both
(`main/machine_link.cpp`):

| JP1 column | Inner / outer row | Connected to |
|---|---|---|
| 1–2 | 3V3 / 5V | nothing |
| 3 | GND / GND | machine GND, the divider's 2 kΩ, the reed switch's other side |
| 4 | GPIO52 / GPIO33 | machine TX through a 1 kΩ / 2 kΩ divider (the Gicar board is a 5 V system) |
| 5 | GPIO51 / GPIO31 | optional, usually left free: machine RX (3.3 V is enough for it), only if reliably identified ([why](../README.md#connecting-to-the-machine)) |
| 6 | GPIO50 / GPIO30 | reed switch |

```
machine TX ──[ 1 kΩ ]──┬──► column 4
                       │
                   [ 2 kΩ ]
                       │
                      GND (column 3)
```

Leave the far end alone: the four outer pins of columns 10–13 belong to the C6.
`http://marax-display.local/diag` shows what arrives on each row: lines read and damaged, the
serial polarity (found by itself; the V2 sends inverted, our V1 doesn't), and the reed
switch with how long it was last closed.

Sources: the panel's init sequence is from ESPHome's
[`JC4880P443` model](https://github.com/esphome/esphome/blob/dev/esphome/components/mipi_dsi/models/guition.py),
the C6 pins from [Guition's board files](https://github.com/Guition-JC/Guition/tree/main/components/board/guition_boards/jc4880p443),
and the pin map from a [schematic-traced reference](https://github.com/alexex1993/mcu-skills/blob/main/skills/esp32/esp32p4-jc4880p443/reference/board-hardware.md).

## Status

- [x] All screens in LVGL 9, rendered on a PC: Ready, warm-up, out of the brew range,
      brewing, shot done, bean picker, recipe editor, screensaver
- [x] Board bring-up: display, touch, WiFi through the C6 and updates over WiFi run on the
      board; the machine's serial line and the reed switch are read on the real machine
- [x] A real shot timed and counted on the display
- [x] Machine and warm-up logic of the ESP8266/OLED version (`main/timer_logic.cpp`): status, warm-up
      with its curve, shot detection and counter, screensaver, display off, and the
      timer's web page at `http://marax-display.local/` with the same API
- [x] Bag photos on the picker and the Ready screen, as 240 px PNG thumbnails from Open
      Beans (`?size=240`, [open-beans#5](https://github.com/thkleinert/open-beans/pull/5)),
      decoded with LVGL's lodepng
- [x] Open Beans: the open bags and recipes, polled every minute; edited recipes and taken
      grind suggestions are saved back ([display API](https://github.com/thkleinert/open-beans/pull/2)).
      The picked bean is kept across restarts; the clock comes from NTP, in the time zone set
      on the web page (`TIMEZONE` in secrets.h until then)
- [x] Scanning a new bag: the camera's live picture at 5 frames a second, the photo, and
      the result on the display
- [x] Scanning end to end: the photo goes to `POST /api/display/scan`, the bag it reads is
      added through `/api/display/beans` ([open-beans#6](https://github.com/thkleinert/open-beans/pull/6))
- [x] Beans and recipes stored on the display without Open Beans, edited on the web page
      (rendered in the simulator and tested on a PC; not yet run on the board)
- [x] Widgets on Ready's right half: the bean, the shots or the clock, set on the web page
      or swiped (rendered in the simulator; not yet run on the board)
- [x] An optional steam minimum, set on the web page: FLUSH FIRST instead of READY until
      steam reaches it, and after the flush PREPARING until coffee and steam are both ready
      (run on the machine)
- [x] REFILL WATER when the heater stays off for 20 s while steam is 1 °C or more below its target
      (tank pulled at rest: the heater stays off, REFILL WATER, and back to SETTLING when it returns)

## Layout

```
main/              the firmware: board.c (panel, touch, backlight), display.c (LVGL),
                   net.c (WiFi, mDNS), ota.c (updates, /diag), web.cpp (the timer's web page),
                   timer_logic.cpp (status, warm-up, shots), machine_link.cpp
                   (serial line, reed switch), bean_source.* (where the beans come from),
                   open_beans.c (display API), open_beans_scan.c (scanning and adding a
                   bag), local_source.c (the beans stored on the display), camera.c (still
                   and live picture), app.c (what the screens show, what taps do), main.c,
                   web_page.h (the page itself)
src/machine.h      the serial-line parser (test/machine_test.cpp)
src/warmup.h       the end of the warm-up (test/warmup_test.cpp)
src/posix_tz.*     the check of a time zone from the web page (test/posix_tz_test.cpp)
src/day_count.h    when today's shot count starts again (test/day_count_test.cpp)
src/brew_status.h  READY or not: brew range and steam minimum (test/brew_status_test.cpp)
src/water.h        the empty water tank: the heater off while steam is low (test/water_test.cpp)
src/ui/            the screens, plain C on LVGL 9, shared by the firmware and sim/
  ui.h             the model the firmware fills and the calls to show screens
  ui_theme.h       colours, icons and small builders
  ui_format.*      number, time and date formatting (tested on a PC: test/ui_format_test.cpp)
  ui_parts.*       top bar, temperature scale and screen shared by several screens
  ui_ready.c       Ready: temperature, steam, the last shot, and a widget's slot; while
                   settling, preparing or heating, the temperature large on a tinted card
  ui_no_water.c    REFILL WATER, the whole screen
  ui_widget.*      the widgets Ready can show (see Widgets)
  ui_widget_bean.c   the bean and its recipes, a tap opens the picker
  ui_widget_shots.c  today's shots, the recent ones, the last and the average
  ui_widget_clock.c  time and date
  ui_warmup.c      warm-up countdown and temperature curve
  ui_brewing.c     shot time against the recipe's target zone
  ui_shot_done.c   verdict, last shots, grind suggestion
  ui_picker.c      "Which bean are you grinding?"
  ui_editor.c      recipe steppers, saved to Open Beans or the display
  ui_scan.c        scanning a new bag: live picture, reading, result
  ui_screensaver.c the bean, the clock, the last shot
  img_bean.c       generated by tools/make-bean.py, don't edit
  fonts/           generated by tools/make-fonts.sh, don't edit
src/shot_rules.*   target zone, verdict and grind suggestion (test/shot_rules_test.cpp)
src/local_beans.*  the beans stored on the display: changes, checks, the file
                   (test/local_beans_test.cpp)
```

## How the Screens Are Driven

The screens only draw a `ui_model_t` (`src/ui/ui.h`) that `main/app.c` fills from the
timer logic and the bean source. The same code renders in the [simulator](../README.md#simulator-and-tests).

Taps don't change screens on their own: the UI reports where a tap asks to go
(`ui_set_nav_cb`), a picked bean (`ui_set_bean_cb`), an edited recipe (`ui_set_save_cb`),
a grind suggestion taken (`ui_set_grind_cb`), a tap on the scan screen (`ui_set_scan_cb`)
or a swipe to another widget (`ui_set_widget_cb`), and the firmware decides what to show.

## Bean Sources

`main/bean_source.h` is all `app.c`, the camera and `/diag` know about where beans come
from: the list of bags (`bean_list_t`: the screens' `ui_bean_t` with the source's ids),
saving a recipe's four values, a refresh and the picker's sync line, scanning and adding
a bag, and a description for `/diag`. `bean_source.c` sends each call to one of two
sources, chosen by `OPEN_BEANS_URL` at build time:

```c
ui_bean_source_t bean_source_kind(void);
void bean_source_start(bean_changed_cb_t changed);
void bean_source_get(bean_list_t *out);
void bean_source_refresh(void);
void bean_source_sync_text(char *text, size_t size);
bool bean_source_save(int recipe_id, const ui_recipe_t *recipe, bean_saved_cb_t done);
void bean_source_describe(char *text, size_t size);
bool bean_source_can_scan(void);
uint32_t bean_source_scan(uint8_t *jpeg, size_t size, bean_scanned_cb_t done);
uint32_t bean_source_add(const bean_found_t *found, bean_added_cb_t done);
void bean_source_scan_cancel(void);
```

**Open Beans** (`open_beans.c`, `open_beans_scan.c`): polls the display API every minute,
loads the bag photos, saves through `PATCH /api/display/recipes/<id>`, scans and adds bags.

**Stored on the display** (`OPEN_BEANS_URL` empty; `local_source.c` with the plain C in
`src/local_beans.c`): a task of its own mounts LittleFS on the `storage` partition at
`/storage` (the partition table is unchanged), loads `/storage/beans.bin` into PSRAM and
writes every change back; LittleFS commits a file when it's closed, so a power cut keeps
the old one whole. It formats the partition only when its first 8 KB are blank (the first
start); if one holding data doesn't mount, e.g. after a LittleFS format change, it's left
as it is, `/diag` says so and the web page's changes answer `500`. The file is versioned
and has a CRC-32, and loading it runs every bag and recipe through the same checks as the
web page's changes; one that fails is renamed to `/storage/beans.bad` (replacing an older
one) before anything new is written. Names are refused if they hold characters outside
the text fonts' range (see Fonts). Limits: 12 bags (as many as the picker shows), 6 recipes each, names of
47 (roaster), 63 (bean) and 39 (recipe) bytes of UTF-8; a full file is about 6 KB. The
web page's changes (`web.cpp`) go through `local_source_edit`, which waits until the file
is written and the display shows the change (answering `202` if that takes over 5 s). Bags have no photo (the screens show the
bag's colour), recipes no template: the editor steps dose by 0.1 g, yield by 0.5 g, grind
by 0.5 and time by 1 s. Each source keeps its own picked bean in NVS.

`app.c` sets `model.source`, and `model.beans` while there's something to pick: always
with Open Beans, with the local source once a bag is stored. Without, the Bean widget
leaves its slot empty: Ready shows the default target zone and, for the local source, the
web page's address; the brewing screen names that zone, and `on_nav` ignores the picker. Only Open
Beans scans: without it the picker has no scan card, `on_nav` ignores the scan, the
camera task isn't started and `/camera.jpg` isn't registered.

## Widgets

Ready's right half is a slot for one widget (`src/ui/ui_widget.h`); the left half, the
machine, stays. `model.widget` says which one, and `app.c` fills it: the one set on the
web page (`POST /api/settings`) or swiped to, stored in NVS (`app`/`widget`), else Bean,
so a display without beans looks as it did before widgets. Ready builds a widget when
it's first shown and deletes it again when another one takes its place, so only one is in
memory.

```c
typedef struct {
  ui_widget_id_t id;
  const char *key;  // "bean": stored in NVS, sent and taken by /api/settings
  const char *name; // "Bean": on the web page
  void (*create)(lv_obj_t *slot, lv_obj_t *corner);
  bool (*update)(const ui_model_t *m);
} ui_widget_t;
```

To add one:

1. Its id in `ui_widget_id_t` (`src/ui/ui.h`), before `UI_WIDGET_COUNT`; new ones go at
   the end, the stored setting is the number.
2. `src/ui/ui_widget_<name>.c` with a `const ui_widget_t ui_widget_<name>`. `create` builds
   it in `slot` (300 × 384 px; a `ui_card` of `LV_PCT(100)` both ways looks like the
   others), keeping its objects in statics; `update` draws the model on every update of
   Ready, about once a second, and returns true. Return false when there's nothing to
   show: Ready then gives the coffee card the whole width and shows `corner`, a box at its
   top right (the Bean widget says there where to add beans). Taps go on the widget's own
   objects; `ui_nav_clicked` asks for a screen. A sideways swipe is Ready's, over the slot
   or, while the slot is hidden, over the right part of the coffee card, so the swipe
   always leads on to the next widget; keep the corner's objects unclickable.
3. Its entry in the list in `src/ui/ui_widget.c`. The web page lists it from
   `GET /api/settings`, and the swipe steps through the list's order.
4. What it needs that the model doesn't have yet: a field in `ui_model_t`, filled in
   `app.c` or `timer_logic.cpp`. Text only with the glyphs the fonts have (see Fonts:
   the large digit fonts have digits, `:`, `.`, `+`, `−` and `°` only).
5. A scene in `sim/main.c` to see it, and tests for any logic outside LVGL.

The source files in `src/ui/` are picked up by the firmware's and the simulator's builds
without listing them.

## Clock and Time Zone

`app.c` starts SNTP (`pool.ntp.org`) once the network is up and sets `TZ` from the time
zone set on the web page (NVS `app`/`tz`), else `TIMEZONE` from secrets.h, else
`CET-1CEST,M3.5.0,M10.5.0/3`. A new time zone is checked by `src/posix_tz.c` against
what the C library (picolibc's `tzset`) reads, since it would take a broken one as UTC
without a word, and applied at once with the display locked. The clock counts as unknown
(`model.hour` -1) while the year is before 2025.

## Fonts

The screens use Space Grotesk for numbers and headings, Inter for text, and Lucide
icons, converted to LVGL bitmaps at the sizes the screens use. To change a size or
add characters, edit `tools/make-fonts.sh` and run it (needs Node and Python 3):

```bash
tools/make-fonts.sh
```

The screensaver's bean and its glow are drawn by `python3 tools/make-bean.py` (no
dependencies) as anti-aliased images.

The fonts' licenses are listed under [Credits and Licenses](../README.md#credits-and-licenses).
