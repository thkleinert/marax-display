# maraXcode

A shot timer and status display for the Lelit Mara X, on a 4.3" 800×480 ESP32-P4 touch
display. It reads the machine's serial line for the coffee and steam temperatures, tells
you when the heat exchanger has settled in the brew range, counts down the warm-up after
switching on, and times every shot from a reed switch on the pump. With
[Open Beans](https://github.com/thkleinert/open-beans) it also shows the bean you're
grinding with its recipes and bag photo, judges each shot against the recipe and suggests
the next grind setting. Over WiFi it serves a small live web page and takes firmware
updates. No cloud, no app.

<p align="center">
  <img src="docs/display/ready-photo.png" width="440" alt="Ready: coffee 93 °C in the brew range, steam, last shot and shots today; on the right the picked bean with its photo and the Espresso Double recipe" />&nbsp;
  <img src="docs/display/shot-slow.png" width="440" alt="Shot done: 33.1 s, 5.1 s slower than the 28 s recipe, with the last shots and a suggestion to grind one step coarser" />
</p>

The first version ran on an ESP8266 with a 128×64 OLED; it lives on at the git tag
[`esp8266-oled`](https://github.com/thkleinert/maraXcode/tree/esp8266-oled).

## Contents

- [The Screens](#the-screens)
- [How It Works](#how-it-works)
- [Hardware](#hardware)
- [Wiring](#wiring)
- [Setup](#setup)
- [Open Beans (Optional)](#open-beans-optional)
- [Web Page and API](#web-page-and-api)
- [Simulator and Tests](#simulator-and-tests)
- [Project Layout](#project-layout)
- [Credits and Licenses](#credits-and-licenses)

## The Screens

**Ready** shows the coffee (heat exchanger) temperature against the brew range, steam,
the last shot and today's shots, and next to it the bean you're grinding, with its bag
photo and the recipe's dose, yield, grind and time. Tap a recipe to switch to it.
**Shot done** judges the shot against the recipe's target time and, when it ran fast or
slow, suggests a grind setting, saved back to Open Beans with one tap. It stays for a
minute.

<p align="center">
  <img src="docs/display/brewing.png" width="440" alt="Brewing: 21 s counting up, with the recipe's target zone on the bar" />&nbsp;
  <img src="docs/display/warmup.png" width="440" alt="Warm-up: time left from the learned warm-up time and the temperature curve so far" />
</p>

**Brewing** shows up after half a second of pump and counts the shot up live against
the target zone: 3 s either side of the recipe's time, or 25–35 s without a recipe.
**Warm-up** counts down from the warm-up time the display has learned from earlier cold
starts and draws the temperature curve so far.

<p align="center">
  <img src="docs/display/picker-photos.png" width="440" alt="Bean picker: the open bags from Open Beans with their photos, the picked one marked" />&nbsp;
  <img src="docs/display/editor-changed.png" width="440" alt="Recipe editor: dose, yield, grind and time with steppers and Save" />
</p>

**Which bean are you grinding?** opens with a tap on the bean and lists the open bags
from Open Beans. Tap one, and Ready shows its recipes. **Adjust recipe** changes dose,
yield, grind and time in the steps the recipe's template allows, and saves them to Open
Beans.

<p align="center">
  <img src="docs/display/scan-preview.png" width="440" alt="Scan a new bag: the camera's live picture in a portrait frame, what to do, Cancel and Take photo" />&nbsp;
  <img src="docs/display/scan-result.png" width="440" alt="Found on the label: the brand and name Open Beans read, with the roaster's photo, Cancel, Retake and Add bag" />
</p>

**Scan a new bag**, the last card on the picker, shows the camera's live picture: hold
the bag's label up to the screen and take a photo. Open Beans reads brand and name from
it and looks for the roaster's photo (up to two and a half minutes), and **Add bag**
adds it as an open bag there and picks it here.

<p align="center">
  <img src="docs/display/settling.png" width="440" alt="Settling: coffee 98 °C above the brew range" />&nbsp;
  <img src="docs/display/screensaver.png" width="440" alt="Screensaver: a glowing coffee bean, the clock, the last shot and today's count" />
</p>

Out of the brew range, after a shot or steaming, the screen shows only the temperature
on its way back (**Settling** or **Heating**). After 15 minutes without the pump or a
tap, the screensaver dims the display; after 10 minutes without data from the machine,
it goes dark, and it comes back on its own when the machine does. The BOOT button on the
side steps the brightness through 100, 60 and 30 %.

<p align="center">
  <img src="docs/display/ready-no-open-beans.png" width="440" alt="Ready without Open Beans: the coffee temperature across the whole width, steam, last shot, today and the 25–35 s target zone" />
</p>

**Without Open Beans** the display is the timer alone: Ready gives the coffee card the
whole width and shows the 25–35 s target zone, and there's no bean, recipe, picker or
scanning. See [Open Beans (Optional)](#open-beans-optional).

The pictures come from the [simulator](#simulator-and-tests), with drawn stand-ins for
the bag photos.

## How It Works

The Mara X sends a status line about once a second at 9600 baud:

```
C1.06,116,124,093,0840,1,0
```

| Field | Example | Meaning |
|---|---|---|
| Mode + firmware | `C1.06` | `C` coffee priority, `V` steam priority; firmware version |
| Steam temperature | `116` | °C |
| Steam target | `124` | °C |
| Heat exchanger temperature | `093` | °C, shown as *coffee* temperature |
| Fast-heat countdown | `0840` | s (not used) |
| Heating element | `1` | `1` on, `0` off |

Lines whose fields don't have the machine's fixed widths are dropped, so a line that lost
a byte can't turn `096` into 6 °C. If no line arrives for 5 seconds, the display sends
XON (`0x11`) to ask the machine to start sending again. The serial polarity is found by
itself: the Mara X V2 sends inverted, the V1 doesn't.

| Status | Condition |
|---|---|
| **WARMING UP** | after switching on cold, until the heat exchanger has settled (below) |
| **HEATING** | below the brew range, or still rising by 2 °C or more over the last minute (or less than a minute of data yet) |
| **SETTLING** | above the brew range and not rising (`COOLING` on the web page) |
| **READY** | in the brew range (93–94 °C by default) and no longer rising |
| **NO DATA** | no valid line from the machine |

After switching on, the heat exchanger overshoots before it settles. The warm-up ends
once the coffee temperature has overshot to at least 97 °C and then stayed for 2 minutes
in the band from the bottom of the brew range to one degree above its top; passing
through the brew range on the way up doesn't count. If it never overshoots, because the
machine was still warm or the display restarted, 5 minutes in that band end it. Dips out
of the band shorter than 10 s are ignored. Every cold start (below 40 °C) is timed, so
the next countdown uses your machine's real warm-up time; until the first one is
measured, it assumes 30 minutes.

Pump runs of 20 seconds or more count as shots: they update the last shot time, the
shot counter and today's count. Shorter runs, like flushes and the boiler refill, don't.
The vibratory pump makes the reed switch flutter at 50 Hz while it runs, and the serial
wire next to it couples a spike into it with every line; the firmware tells the two
apart (`timer-p4/main/machine_link.cpp`).

The shot count, the last shot, the learned warm-up time, the brew range, the picked bean
and the brightness are kept in flash and survive power cuts and updates.

## Hardware

- **Guition JC4880P443C** (`_I_W_Y`): ESP32-P4 with 16 MB flash and 32 MB PSRAM, a 4.3"
  480×800 IPS panel (ST7701S, MIPI-DSI) with GT911 touch, an ESP32-C6 for WiFi, and an
  OV02C10 camera (only used for scanning bags into Open Beans, off without it). The firmware shows its screens landscape.
- A **reed switch** next to the Mara X's pump, closed while the pump runs.
- A connection to the machine's **serial interface** (TX, RX, GND).
- A **1 kΩ and a 2 kΩ resistor** for the divider on the machine's TX line.
- A 5 V supply for the display through its USB-C port.

More about the board (pins, buttons, camera): [`timer-p4/README.md`](timer-p4/README.md#the-board).

## Wiring

Everything goes to the 2×13 header **JP1** on the back of the display. Pin 1 is at the
end above the two USB-C ports; the odd pins form the row towards the middle of the board.

| JP1 pin | Signal | Connected to |
|---|---|---|
| 1 | 3V3 | nothing |
| 2 | 5V | nothing: **don't connect the machine's lines here** |
| 5 | GND | machine GND, the divider's 2 kΩ, the reed switch's other side |
| 7 | GPIO52 | machine TX, through the 1 kΩ / 2 kΩ divider |
| 9 | GPIO51 | machine RX (3.3 V is enough for it) |
| 11 | GPIO50 | reed switch (internal pull-up, closed pulls it to GND) |

The machine's controller is a 5 V system, so its TX goes through a divider to about
3.3 V before it reaches the ESP32-P4:

```
machine TX ──[ 1 kΩ ]──┬──► JP1 pin 7 (GPIO52)
                       │
                   [ 2 kΩ ]
                       │
                      GND (JP1 pin 5)
```

The pins of the outer row next to these (8, 10, 12: GPIO33, 31, 30) work the same way;
the firmware listens on both rows. `http://marax-display.local/diag` shows what arrives
on each: lines read and damaged, the serial polarity, and the reed switch.

## Setup

### 1. Install ESP-IDF

The firmware needs [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/latest/esp32p4/get-started/)
6.1, at a commit of the 6.1 branch after the v6.1.1 release (revision v3 of the P4 needs a
MIPI-DSI timing fix that came after it):

```bash
git clone --branch release/v6.1 https://github.com/espressif/esp-idf.git ~/esp/esp-idf-v6.1
cd ~/esp/esp-idf-v6.1 && git checkout 1c8a2feb81 && git submodule update --init --recursive
./install.sh esp32p4
```

This works on Linux and macOS (Apple Silicon included).

### 2. Add Your Settings

```bash
cp timer-p4/secrets.h.example timer-p4/secrets.h
```

Fill in your WiFi name and password and choose an OTA password; it protects updates and
the settings on the web page. Set `OPEN_BEANS_URL` and `OPEN_BEANS_TOKEN`, or leave both
empty to run [without Open Beans](#open-beans-optional). `WIFI_COUNTRY` and `TIMEZONE`
are optional. `secrets.h` is ignored by git; never commit it.

### 3. Build

```bash
cd timer-p4
. ~/esp/esp-idf-v6.1/export.sh
idf.py build
```

The component versions are pinned in `timer-p4/dependencies.lock`.

### 4. First Flash over USB

Use the USB-C port marked full speed (the P4's own USB serial; the other one only powers
the board). On Linux, name the port by its id so nothing else on the computer gets
flashed:

```bash
idf.py -p /dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_* flash monitor
```

On a Mac the port is `/dev/cu.usbmodem…`. The first flash sets up two app slots for
updates over WiFi.

### 5. Later Updates over WiFi

```bash
idf.py build && ../tools/ota-p4.sh
```

[`tools/ota-p4.sh`](tools/ota-p4.sh) posts the build to `http://marax-display.local/ota`
with `OTA_PASSWORD` (pass an IP address as its argument if `.local` names don't resolve).
The display restarts into it, and if the new build doesn't reach the network within 90
seconds, it goes back to the previous one by itself. `http://marax-display.local/diag`
shows the running version.

The shot count starts at 0; set your machine's count on the web page under **Settings**.

## Open Beans (Optional)

[Open Beans](https://github.com/thkleinert/open-beans) is a separate web app for your
coffee beans and recipes. With it, the display polls the open bags and their recipes
every minute, shows the bag photos, saves edited recipes and taken grind suggestions,
and adds bags scanned with the camera. Set `OPEN_BEANS_URL` to your instance and
`OPEN_BEANS_TOKEN` to its `DISPLAY_TOKEN` (see the Open Beans README, "Connect an
Espresso Machine Display").

To run without it, leave `OPEN_BEANS_URL` empty (`""`). The display then makes no
requests to Open Beans, Ready shows no bean card and nothing opens the picker; the camera
stays off and `/camera.jpg` isn't served. Every shot is timed against the 25–35 s default
zone.

## Web Page and API

Open **http://marax-display.local** on any device in the same WiFi. The page updates
every second: status, temperatures, steam target, coffee or steam priority, the warm-up
progress, a live shot timer, and a chart of the last hour with every shot marked. It's a
single self-contained page with light and dark mode and no external requests.

<p align="center">
  <img src="docs/screenshots/web-ready.png" width="260" alt="Web page with temperatures, last shot, shot count and an hour of temperature history" />&nbsp;
  <img src="docs/screenshots/web-brew.png" width="260" alt="Web page during a shot, with a live timer and target zone" />&nbsp;
  <img src="docs/screenshots/web-warmup.png" width="260" alt="Web page during warm-up with time left" />
</p>

| Endpoint | What it does |
|---|---|
| `GET /api/status` | Status, temperatures, heater, mode, pump and brew time, last shot, shot counts, warm-up progress |
| `GET /api/history` | Coffee and steam temperature every 10 s for the last hour (oldest first, `0` = no data) and the recent shots |
| `POST /api/shot-count` | Sets the shot count; form fields `count` and `password` (the OTA password) |
| `POST /api/brew-range` | Sets the brew range in °C; form fields `min`, `max` and `password` |
| `GET /diag` | Plain-text diagnostics: version, serial line, reed switch, Open Beans, camera (no password) |
| `GET /camera.jpg` | Takes a 1920×1080 still with the camera, with the `X-OTA-Password` header; only when Open Beans is set up |
| `POST /ota` | A new firmware build, with the `X-OTA-Password` header |

```bash
curl http://marax-display.local/api/status
curl -H "X-OTA-Password: <OTA_PASSWORD>" -o still.jpg http://marax-display.local/camera.jpg
```

Everything is plain HTTP on your local network. The settings, updates and camera stills
need the OTA password (it travels unencrypted, like everything else here); a wrong or
missing one gets `401`. The page, `/api/status`, `/api/history` and `/diag` need none.
`/diag` shows the firmware version and uptime, what arrives on the serial line and the
reed switch, the button and I2C bus, how the last Open Beans sync, camera still and scan
went, and free memory; it shows no passwords, tokens, WiFi details or the Open Beans
address. Anyone on the network can read these, so keep the display on a network you
trust.

## Simulator and Tests

The screens are plain C on LVGL and also build on a PC. The simulator renders every
screen with sample data into PNG files, without a display or SDL:

```bash
make -C sim -j4        # downloads LVGL once, builds, writes sim/out/*.png
```

It needs a C compiler, make, curl and tar. The sample data lives in
[`sim/main.c`](sim/main.c), which also taps the touch screen where a scene needs it. The
pictures in this README are its output, put into a drawing of the display by
[`tools/bezel.py`](tools/bezel.py) (needs Pillow):

```bash
python3 tools/bezel.py sim/out docs/display ready-photo shot-slow brewing warmup \
  picker-photos editor-changed settling screensaver scan-preview scan-result ready-no-open-beans
```

The logic without hardware is tested with plain g++, from the repository root:

```bash
g++ -std=c++17 -I timer-p4/src test/machine_test.cpp -o /tmp/machine_test && /tmp/machine_test
g++ -std=c++17 -I timer-p4/src test/warmup_test.cpp -o /tmp/warmup_test && /tmp/warmup_test
g++ -std=c++17 -I timer-p4/src test/shot_rules_test.cpp timer-p4/src/shot_rules.c -o /tmp/shot_rules_test && /tmp/shot_rules_test
g++ -std=c++17 -I timer-p4/src/ui test/ui_format_test.cpp timer-p4/src/ui/ui_format.c -o /tmp/ui_format_test && /tmp/ui_format_test
```

They cover the serial-line parser, the end of the warm-up against recorded warm-ups, the
target zone and grind suggestion, and the number formatting.

## Project Layout

```
timer-p4/        the firmware (ESP-IDF), see timer-p4/README.md
  main/          board, display, network, updates, web page, machine link, timer logic,
                 Open Beans, camera, and app.c, which decides what the screens show
  src/           plain C/C++ shared with the tests: machine.h (serial-line parser),
                 warmup.h (end of the warm-up), shot_rules.* (target zone, grind suggestion)
  src/ui/        the screens, plain C on LVGL 9, shared by the firmware and sim/
  secrets.h.example
sim/             renders the screens to PNG on a PC
test/            unit tests, plain g++
tools/           ota-p4.sh (updates over WiFi), bezel.py (README pictures),
                 make-fonts.sh and make-bean.py (generated UI assets)
docs/            the pictures in this README
licenses/        the third-party license texts (see Credits and Licenses)
```

## Credits and Licenses

maraXcode is released under the [MIT License](LICENSE).

It includes or builds on:

- [LVGL](https://github.com/lvgl/lvgl) 9.6, MIT License, for the screens (fetched by the
  ESP-IDF component manager and by `sim/Makefile`, not stored here)
- [ESP-IDF](https://github.com/espressif/esp-idf) and Espressif's components for the
  panel, touch, WiFi through the C6, mDNS and cJSON (see
  [`timer-p4/main/idf_component.yml`](timer-p4/main/idf_component.yml)), Apache License 2.0
  (cJSON: MIT)
- [Space Grotesk](https://github.com/floriankarsten/space-grotesk) (Copyright 2020 The Space
  Grotesk Project Authors) and [Inter](https://github.com/rsms/inter) (Copyright (c) 2016
  The Inter Project Authors), both SIL Open Font License 1.1
  ([`licenses/OFL-SpaceGrotesk.txt`](licenses/OFL-SpaceGrotesk.txt),
  [`licenses/OFL-Inter.txt`](licenses/OFL-Inter.txt)), and [Lucide](https://lucide.dev)
  icons, ISC License, some of them derived from Feather, MIT License
  ([`licenses/Lucide-ISC-and-Feather-MIT.txt`](licenses/Lucide-ISC-and-Feather-MIT.txt));
  converted to LVGL bitmaps in `timer-p4/src/ui/fonts/` by
  [`tools/make-fonts.sh`](tools/make-fonts.sh)
- The OV02C10 camera's register table in `timer-p4/main/camera.c`, from Espressif's
  `esp_cam_sensor` driver (Copyright 2024 Espressif Systems (Shanghai) CO LTD), Apache
  License 2.0 ([`licenses/Apache-2.0.txt`](licenses/Apache-2.0.txt))
- The panel's init sequence in `timer-p4/main/board.c`, from ESPHome's
  [`JC4880P443` model](https://github.com/esphome/esphome/blob/dev/esphome/components/mipi_dsi/models/guition.py),
  MIT License (ESPHome's Python code)

The full texts of these licenses are in [`licenses/`](licenses/).

The ESP8266 version this grew from started from
[alexrus/marax_timer](https://github.com/alexrus/marax_timer) (MIT License, Copyright (c)
2020 Alex Rus).
