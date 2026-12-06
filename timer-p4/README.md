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
last capture. Without Open Beans the camera task isn't started and `/camera.jpg` isn't
served. The sensor sits turned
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
- [ ] A real shot timed and counted on the display (the flush and warm-up are, so far)
- [x] Machine and warm-up logic of the ESP8266/OLED version (`main/timer_logic.cpp`): status, warm-up
      with its curve, shot detection and counter, screensaver, display off, and the
      timer's web page at `http://marax-display.local/` with the same API
- [x] Bag photos on the picker and the Ready screen, as 240 px PNG thumbnails from Open
      Beans (`?size=240`, [open-beans#5](https://github.com/thkleinert/open-beans/pull/5)),
      decoded with LVGL's lodepng
- [x] Open Beans: the open bags and recipes, polled every minute; edited recipes and taken
      grind suggestions are saved back ([display API](https://github.com/thkleinert/open-beans/pull/2)).
      The picked bean is kept across restarts; the clock comes from NTP (`TIMEZONE` in secrets.h)
- [x] Scanning a new bag: the camera's live picture at 5 frames a second, the photo, and
      the result on the display
- [x] Scanning end to end: the photo goes to `POST /api/display/scan`, the bag it reads is
      added through `/api/display/beans` ([open-beans#6](https://github.com/thkleinert/open-beans/pull/6))

## Layout

```
main/              the firmware: board.c (panel, touch, backlight), display.c (LVGL),
                   net.c (WiFi, mDNS), ota.c (updates, /diag), web.cpp (the timer's web page),
                   timer_logic.cpp (status, warm-up, shots), machine_link.cpp
                   (serial line, reed switch), open_beans.c (display API), open_beans_scan.c
                   (scanning and adding a bag), camera.c (still and live picture), app.c
                   (what the screens show, what taps do), main.c, web_page.h (the page itself)
src/machine.h      the serial-line parser (test/machine_test.cpp)
src/warmup.h       the end of the warm-up (test/warmup_test.cpp)
src/ui/            the screens, plain C on LVGL 9, shared by the firmware and sim/
  ui.h             the model the firmware fills and the calls to show screens
  ui_theme.h       colours, icons and small builders
  ui_format.*      number formatting (tested on a PC: test/ui_format_test.cpp)
  ui_parts.*       top bar, temperature scale and screen shared by several screens
  ui_ready.c       Ready: temperature, the bean and its recipes
  ui_warmup.c      warm-up countdown and temperature curve
  ui_out_of_range.c  settling or heating towards the brew range
  ui_brewing.c     shot time against the recipe's target zone
  ui_shot_done.c   verdict, last shots, grind suggestion
  ui_picker.c      "Which bean are you grinding?"
  ui_editor.c      recipe steppers, saved to Open Beans
  ui_scan.c        scanning a new bag: live picture, reading, result
  ui_screensaver.c the bean, the clock, the last shot
  img_bean.c       generated by tools/make-bean.py, don't edit
  fonts/           generated by tools/make-fonts.sh, don't edit
src/shot_rules.*   target zone, verdict and grind suggestion (test/shot_rules_test.cpp)
```

## How the Screens Are Driven

The screens only draw a `ui_model_t` (`src/ui/ui.h`) that `main/app.c` fills from the
timer logic and Open Beans. The same code renders in the [simulator](../README.md#simulator-and-tests).

Taps don't change screens on their own: the UI reports where a tap asks to go
(`ui_set_nav_cb`), a picked bean (`ui_set_bean_cb`), an edited recipe (`ui_set_save_cb`),
a grind suggestion taken (`ui_set_grind_cb`) or a tap on the scan screen (`ui_set_scan_cb`),
and the firmware decides what to show.

**Without Open Beans** (`OPEN_BEANS_URL` empty), `open_beans_enabled()` is false:
`open_beans_start` starts no task, the scan and save calls return at once and make no
requests, the camera task isn't started and `/camera.jpg` isn't registered, and `/diag`
says Open Beans isn't set up. `app.c` sets `model.open_beans` to
false, so Ready hides the bean card and shows the default target zone instead, the
brewing screen names that zone, and `on_nav` ignores the picker and the scan.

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
