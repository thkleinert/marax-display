# MaraX Timer for the 4.3" ESP32-P4 display

Work in progress: the next version of the timer, on a 4.3" 800×480 IPS touch display
with an ESP32-P4 (and an ESP32-C6 for WiFi). It keeps everything the OLED version does
and adds the recipes of the bean you're grinding from
[Open Beans](https://github.com/thkleinert/open-beans), including adjusting them after
a shot. The screens follow the
[mockups](https://claude.ai/artifact/Vf7nTAnb7ENR5xcea6Ysi4) (landscape).

The ESP8266 version in [`../timer`](../timer) stays the working firmware until this one
runs on the board.

## The Screens

<p align="center">
  <img src="../docs/display/ready-photo.png" width="440" alt="Ready: coffee 93 °C in the brew range, steam, last shot and shots today; on the right the picked bean with its photo and the Espresso Double recipe" />&nbsp;
  <img src="../docs/display/shot-slow.png" width="440" alt="Shot done: 33.1 s, 5.1 s slower than the 28 s recipe, with the last shots and a suggestion to grind one step coarser" />
</p>

**Ready** shows what the OLED did, the coffee temperature against the brew range, steam,
the last shot and today's shots, and next to it the bean you're grinding, with its bag
photo and the recipe's dose, yield, grind and time. **Shot done** judges the shot against
the recipe's target time and, when it ran fast or slow, suggests a grind setting, saved
back to Open Beans with one tap.

<p align="center">
  <img src="../docs/display/brewing.png" width="440" alt="Brewing: 21 s counting up, with the recipe's target zone on the bar" />&nbsp;
  <img src="../docs/display/warmup.png" width="440" alt="Warm-up: time left from the learned warm-up time and the temperature curve so far" />
</p>

**Brewing** counts the shot up live against the recipe's target zone. **Warm-up** counts
down from the warm-up time the timer has learned from earlier cold starts and draws the
temperature curve so far.

<p align="center">
  <img src="../docs/display/picker-photos.png" width="440" alt="Bean picker: the open bags from Open Beans with their photos, the picked one marked" />&nbsp;
  <img src="../docs/display/editor-changed.png" width="440" alt="Recipe editor: dose, yield, grind and time with steppers and Save" />
</p>

**Which bean are you grinding?** lists the open bags from Open Beans. Tap one, and Ready
shows its recipes. **Adjust recipe** changes dose, yield, grind and time in the steps
the recipe's template allows, and saves them to Open Beans.

<p align="center">
  <img src="../docs/display/scan-preview.png" width="440" alt="Scan a new bag: the camera's live picture in a portrait frame, what to do, Cancel and Take photo" />&nbsp;
  <img src="../docs/display/scan-result.png" width="440" alt="Found on the label: the brand and name Open Beans read, with the roaster's photo, Cancel, Retake and Add bag" />
</p>

**Scan a new bag**, the last card on the picker, shows the camera's live picture: hold
the bag's label up to the screen and take a photo. Open Beans reads brand and name from
it and looks for the roaster's photo (up to two and a half minutes), and **Add bag**
adds it as an open bag there and picks it here.

<p align="center">
  <img src="../docs/display/settling.png" width="440" alt="Settling: coffee 98 °C above the brew range" />&nbsp;
  <img src="../docs/display/screensaver.png" width="440" alt="Screensaver: a glowing coffee bean, the clock, the last shot and today's count" />
</p>

Out of the brew range, after a shot or steaming, the screen shows only the temperature
on its way back. After 15 minutes without the pump or a tap, the screensaver dims the display; after
10 minutes without data from the machine, it goes dark.

The pictures come from the simulator ([below](#see-the-screens-without-the-board)), with
drawn stand-ins for the bag photos.

## Status

- [x] All screens in LVGL 9, rendered on a PC: Ready, warm-up, out of the brew range,
      brewing, shot done, bean picker, recipe editor, screensaver
- [x] Board bring-up: display, touch, WiFi through the C6 and updates over WiFi run on the
      board; the machine's serial line and the reed switch are read on the real machine
- [ ] A real shot timed and counted on the display (the flush and warm-up are, so far)
- [x] Machine and warm-up logic from `../timer` (`main/timer_logic.cpp`): status, warm-up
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
- [ ] Scanning end to end: needs `POST /api/display/scan` and `/api/display/beans` in Open
      Beans ([open-beans#6](https://github.com/thkleinert/open-beans/pull/6)); until then the
      display says scanning isn't set up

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
running on its own 24 MHz oscillator. Espressif's camera driver doesn't support it, so
`main/camera.c` sets it up itself with the vendor's register table: `GET /camera.jpg`
powers it up, exposes in software, takes one 1920×1080 still through the ISP and the
JPEG encoder and stops it again; `/diag` shows the last capture. The sensor sits turned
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
| 5 | GPIO51 / GPIO31 | machine RX (3.3 V is enough for it) |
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

## Build and Flash

Needs [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/latest/esp32p4/get-started/)
6.1. Revision v3 of the P4 needs a fix for MIPI-DSI timing that came to the 6.1 branch
after the v6.1.1 release, so use the branch at the commit this firmware is built with:

```bash
git clone --branch release/v6.1 https://github.com/espressif/esp-idf.git ~/esp/esp-idf-v6.1
cd ~/esp/esp-idf-v6.1 && git checkout 1c8a2feb81 && git submodule update --init --recursive
./install.sh esp32p4
```

Copy `secrets.h.example` to `secrets.h` and fill it in. Then, in `timer-p4/`:

```bash
. ~/esp/esp-idf-v6.1/export.sh
idf.py build
```

The component versions are pinned in `dependencies.lock`, so every machine builds the
same thing. The same steps work on a Mac (Apple Silicon included, no Rosetta).

**The first time, over USB.** Use the USB-C port marked full speed (the P4's own USB
serial; the other one only powers the board). On Linux, name the port by its id so
nothing else on the machine gets flashed:

```bash
idf.py -p /dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_* flash monitor
```

On a Mac the port is `/dev/cu.usbmodem…`.

**After that, over WiFi.** The first flash sets up two app slots. Each later build goes
over the network:

```bash
idf.py build && ../tools/ota-p4.sh
```

It posts the build to `http://marax-display.local/ota` with `OTA_PASSWORD`. The display
restarts into it, and if the new build doesn't reach the network within 90 seconds, it
goes back to the previous one by itself. `http://marax-display.local/diag` shows the
running version.

## Layout

```
main/              the firmware: board.c (panel, touch, backlight), display.c (LVGL),
                   net.c (WiFi, mDNS), ota.c (updates, /diag), web.cpp (the timer's web page),
                   timer_logic.cpp (status, warm-up, shots), machine_link.cpp
                   (serial line, reed switch), open_beans.c (display API), open_beans_scan.c
                   (scanning and adding a bag), camera.c (still and live picture), app.c
                   (what the screens show, what taps do), main.c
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
../sim/            renders the screens to PNG on a PC
../tools/make-fonts.sh
```

## See the Screens Without the Board

```bash
make -C sim -j4        # downloads LVGL once, builds, writes sim/out/*.png
```

Needs a C compiler, make, curl and tar; no display, SDL or Arduino. The sample data
lives in [`../sim/main.c`](../sim/main.c), which also taps the touch screen where a
scene needs it, such as the editor after a few presses of +.

The pictures above are these, put into a drawing of the display (needs Pillow):

```bash
python3 tools/bezel.py sim/out docs/display ready-photo shot-slow brewing warmup \
  picker-photos editor-changed settling screensaver scan-preview scan-result
```

Taps don't change screens on their own: the UI reports where a tap asks to go
(`ui_set_nav_cb`), a picked bean (`ui_set_bean_cb`), an edited recipe (`ui_set_save_cb`),
a grind suggestion taken (`ui_set_grind_cb`) or a tap on the scan screen (`ui_set_scan_cb`),
and the firmware decides what to show.

## Fonts

The screens use Space Grotesk for numbers and headings, Inter for text, and Lucide
icons, converted to LVGL bitmaps at the sizes the screens use. To change a size or
add characters, edit `tools/make-fonts.sh` and run it (needs Node and Python 3):

```bash
tools/make-fonts.sh
```

The screensaver's bean and its glow are drawn by `python3 tools/make-bean.py` (no
dependencies) as anti-aliased images.

- [Space Grotesk](https://github.com/floriankarsten/space-grotesk) by Florian Karsten,
  SIL Open Font License 1.1
- [Inter](https://github.com/rsms/inter) by Rasmus Andersson, SIL Open Font License 1.1
- [Lucide](https://lucide.dev) icons, ISC License
