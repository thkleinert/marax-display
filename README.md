<div align="center">

# MaraX Timer

**Know when your Mara X is ready, and how long your shot ran.**

A shot timer and status display for the Lelit Mara X, built from an ESP8266
and a 128×64 OLED. It reads the machine's serial output to show the coffee
and steam temperature, tells you when the heat exchanger has settled in the
brew range, counts down the warm-up after switching on, and times every shot
from a reed switch on the pump. Over WiFi it serves a small live dashboard
and takes firmware updates. No cloud, no database, no app.

[![ESP8266](https://img.shields.io/badge/ESP8266-NodeMCU%20%2F%20D1%20mini-e7352c?logo=espressif&logoColor=white)](https://github.com/esp8266/Arduino)
[![Arduino](https://img.shields.io/badge/Arduino-C%2B%2B-00878f?logo=arduino&logoColor=white)](https://arduino.github.io/arduino-cli/)
[![SSD1306](https://img.shields.io/badge/OLED-SSD1306%20128%C3%9764-555)](https://github.com/adafruit/Adafruit_SSD1306)
[![OTA](https://img.shields.io/badge/updates-over%20WiFi-4a8fd1)](#4-later-updates-over-wifi)
[![No cloud](https://img.shields.io/badge/cloud-none-3f9a5a)](#how-its-built)

<br />

<img src="docs/screens/ready.svg" width="270" alt="Idle screen: READY, coffee 93°, steam 124°, last shot 28 s, 5437 shots" />&nbsp;
<img src="docs/screens/warmup.svg" width="270" alt="Warm-up screen: HEATING, coffee temperature 71° and a progress bar" />&nbsp;
<img src="docs/screens/brew.svg" width="270" alt="Brew screen: 21 seconds with progress bar and target zone" />

</div>

---

> [!NOTE]
> **Next: a 4.3" touch display.** The [`esp32-p4-display`](timer-p4/README.md) version runs
> the same timer on an 800×480 ESP32-P4 display and adds the bean you're grinding, with
> its recipes and bag photos from [Open Beans](https://github.com/thkleinert/open-beans),
> and grind suggestions after each shot.

<p align="center">
  <img src="docs/display/ready-photo.png" width="420" alt="The 4.3 inch display's Ready screen: coffee 93 °C, steam, last shot, and the picked bean with its recipe" />&nbsp;
  <img src="docs/display/shot-slow.png" width="420" alt="The 4.3 inch display after a slow shot, suggesting a coarser grind" />
</p>

---

## Contents

- [Feature Tour](#feature-tour)
- [How It's Built](#how-its-built)
- [Hardware](#hardware)
- [Setup Guide](#setup-guide)
  - [1. Install the Toolchain](#1-install-the-toolchain)
  - [2. Add Your Credentials](#2-add-your-credentials)
  - [3. First Flash over USB](#3-first-flash-over-usb)
  - [4. Later Updates over WiFi](#4-later-updates-over-wifi)
- [Configuration](#configuration)
- [Web API](#web-api)
- [Project Structure](#project-structure)
- [Credits](#credits)

---

## Feature Tour

### ☕ Ready at a Glance

<img align="right" src="docs/screens/ready.svg" width="300" alt="Idle screen" />

The status line says **READY**, **HEATING** or **COOLING**, with the
lifetime shot count on the right. Below it: the heat exchanger ("coffee")
temperature in large digits, the steam boiler temperature under it, and the
duration of the last shot.

READY means more than "in range": the temperature has to be in the brew
range (93–94 °C by default, adjustable on the web page) **and** must have
stopped rising over the last minute, so a heat
exchanger that is still climbing doesn't count.

The circle at the start of the status line is the heating element: filled
while it heats, hollow while it rests.

<br clear="right" />

### 🌡️ Out of the Window, Nothing Else Matters

<img align="left" src="docs/screens/settling.svg" width="300" alt="SETTLING with coffee temperature 98°" />

When the coffee temperature leaves the brew range, typically right
after a shot or after steaming, the screen shows only what matters now:
**SETTLING** (above the window) or **HEATING** (below it) and the
temperature, large and centered. It switches back to the normal screen as
soon as the temperature is in the window again.

<br clear="left" />

### 🔥 Warm-up Countdown That Learns

<img align="left" src="docs/screens/warmup.svg" width="300" alt="Warm-up screen" />

Switch the machine on and the display shows **HEATING**, the coffee
temperature and a progress bar towards ready, in the same style as the shot
timer. Once the expected time has passed but the heat exchanger is still
settling, the full bar blinks. The web page shows the time left.

After switching on, the heat exchanger overshoots before it settles. So
the warm-up screen stays until the coffee temperature has overshot to at
least 97 °C and then stayed for 2 minutes in the band from the bottom of the
brew range to one degree above its top (93–95 °C by default). Passing through
the brew range on the way up doesn't count. If it never overshoots, because
the machine was still warm or the ESP restarted during a warm-up, 5 minutes
in that band end it instead. Dips out of the band shorter than 10 s are
ignored.

There is nothing to configure: every cold start (coffee temperature below
40 °C) is timed until it is ready and stored on the ESP, so the next
countdown uses your machine's real warm-up time. Until the first one has
been measured, it assumes 30 minutes. Measured times outside 15–45 minutes,
which only a shot or a restart during the warm-up can produce, are ignored.

<br clear="left" />

### ⏱️ Shot Timer with a Target Zone

<img align="right" src="docs/screens/brew.svg" width="300" alt="Brew screen" />

As soon as the pump runs for half a second, the screen switches to a big
seconds counter. The bar below fills over 40 seconds, and two markers frame
the 25–35 s target zone. They are drawn inverted, so they stay visible on
the filled bar.

Pump runs of 20 seconds or more count as a shot: they update the last shot
time and the shot counter. Shorter runs, like flushes and the boiler refill,
don't. After a shot, the screen holds its final time for 5 seconds, blinking,
before it moves on.

<br clear="right" />

### 📱 A Live Dashboard in the Browser

<p align="center">
  <img src="docs/screenshots/web-ready.png" width="260" alt="Web page with temperatures, last shot, shot count and an hour of temperature history" />&nbsp;
  <img src="docs/screenshots/web-brew.png" width="260" alt="Web page during a shot, with a live timer and target zone" />&nbsp;
  <img src="docs/screenshots/web-warmup.png" width="260" alt="Web page during warm-up with time left" />
</p>

Open **http://marax-timer.local** on any device in the same WiFi. The page
is served by the ESP itself and updates every second: status, temperatures,
steam target, coffee or steam priority, the warm-up progress, and a live
shot timer while the pump runs. A chart shows the last hour of both
temperatures with every shot marked, so you can see how the machine
recovers between shots.

It's a single self-contained page with light and dark mode and no external
requests. It stops polling while the tab is in the background, so a
forgotten tab doesn't keep the ESP busy. The history lives in the ESP's memory and starts fresh when the
machine is switched off. It's a dashboard, not a log.

### 🔢 Settings That Survive Everything

The shot count, the last shot time, the measured warm-up time and the brew
range are stored in the ESP's flash, so they survive power cuts and
firmware updates. To change the brew range or correct the shot count, open
**Settings** on the web page and confirm with the OTA password.

### 🌙 Easy on the OLED

OLEDs burn in. After 15 minutes without pump activity, the display dims and the
status and temperature drift slowly across the screen. Any pump run wakes
it, but runs under 10 seconds, like a flush or the boiler refill, bring the
screensaver back after only 5 minutes. After 10 minutes
without data from the machine, the display switches off completely, and it
comes back on its own when the machine does.

<p align="center">
  <img src="docs/screens/screensaver.svg" width="300" alt="Dimmed screensaver with READY and 93°" />
</p>

### 📡 Updates over WiFi

After the first flash over USB, new firmware goes over WiFi (password
protected), so the ESP can stay inside the machine. During an update the
display shows *Updating..*.

---

## How It's Built

One sketch on one ESP8266: no server, no cloud, no database. WiFi is
optional; without it the timer works the same, just without the web page
and OTA updates.

```mermaid
flowchart LR
    subgraph Machine["☕ Lelit Mara X"]
        Serial["Serial output<br/>9600 baud"]
        Pump["Pump +<br/>reed switch"]
    end
    subgraph ESP["ESP8266 · marax-timer"]
        Parse[Parse status line]
        Logic["Status, warm-up,<br/>shot detection"]
        Flash[("Flash<br/>shot count,<br/>last shot, warm-up")]
        Web["Web server<br/>+ OTA"]
    end
    Serial --> Parse --> Logic
    Pump --> Logic
    Logic --> OLED["🖥️ SSD1306 OLED"]
    Logic <--> Flash
    Logic --> Web
    Web -->|"http://marax-timer.local"| Browser["📱 Browser"]
    IDE["💻 arduino-cli / IDE"] -->|OTA| Web
```

The Mara X continuously sends status lines like this one:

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

If no line arrives for 5 seconds, the ESP sends XON (`0x11`) to ask the
machine to start sending again.

| Status | Condition |
|---|---|
| **HEATING** | during warm-up: before the coffee temperature has reached 97 °C. Afterwards: below the brew range, rising by 2 °C or more over the last minute, or less than a minute of data yet |
| **COOLING** | during warm-up: after reaching 97 °C, until the warm-up has ended. Afterwards: above the brew range and not rising |
| **READY** | after warm-up: in the brew range and not rising |
| **NO DATA** | no valid line from the machine |

The brew range is 93–94 °C by default and can be changed on the web page.
The warm-up starts when the machine is switched on with the coffee
temperature below the brew range (the median of the first three lines
decides) and ends as described under
[Warm-up Countdown That Learns](#-warm-up-countdown-that-learns). That rule
lives in `timer/warmup.h`, the parser in `timer/machine.h`, both free of
Arduino code and tested on a computer, the rule against recorded warm-ups:

```bash
g++ -std=c++17 -I timer test/warmup_test.cpp -o /tmp/warmup_test && /tmp/warmup_test
g++ -std=c++17 -I timer test/machine_test.cpp -o /tmp/machine_test && /tmp/machine_test
```

Lines whose fields don't have the machine's fixed widths are dropped.
SoftwareSerial can lose a byte while WiFi is busy, and the first line after
a restart usually starts mid-line; without the check, `096` could read as
6 °C or the countdown `0840` as an 840 °C coffee temperature.

The warm-up state is also kept in the ESP's RTC memory, which survives a
restart (OTA update, crash) but not a power cut. As the ESP gets its power
from the machine, a restart resumes a running warm-up, keeping its elapsed
time and whether it has overshot, and doesn't start a new one on a machine
that was already on, even if it is just below the brew range after a shot.

---

## Hardware

- ESP8266 board: NodeMCU v2 or Wemos D1 mini (both have 4 MB of flash and the same pin labels)
- SSD1306 OLED, 128×64, I²C (address `0x3C`)
- Reed switch next to the pump, closed while the pump runs
- A connection to the Mara X's serial interface

| ESP pin | GPIO | Connected to |
|---|---|---|
| D5 | 14 | Machine TX (ESP receives) |
| D6 | 12 | Machine RX (ESP sends XON) |
| D7 | 13 | Reed switch (other side to GND, internal pull-up) |
| D2 | 4 | OLED SDA |
| D3 | 0 | OLED SCL |
| 3V3 / GND | – | OLED power |

---

## Setup Guide

### 1. Install the Toolchain

With [arduino-cli](https://arduino.github.io/arduino-cli/) (or the same
packages in the Arduino IDE):

```bash
brew install arduino-cli
arduino-cli config init
arduino-cli config add board_manager.additional_urls https://arduino.esp8266.com/stable/package_esp8266com_index.json
arduino-cli core update-index && arduino-cli core install esp8266:esp8266
arduino-cli lib install "Adafruit SSD1306" "Adafruit GFX Library"
```

### 2. Add Your Credentials

```bash
cp timer/secrets.h.example timer/secrets.h
```

Fill in your WiFi name and password and choose an OTA password.
`secrets.h` is gitignored; never commit it.

### 3. First Flash over USB

```bash
arduino-cli compile -b esp8266:esp8266:nodemcuv2 timer
arduino-cli board list    # the ESP shows up as /dev/cu.usbserial-* or /dev/cu.wchusbserial*
arduino-cli upload -b esp8266:esp8266:nodemcuv2 -p /dev/cu.usbserial-10 timer
arduino-cli monitor -p /dev/cu.usbserial-10 -c baudrate=9600
```

The serial monitor shows `Shot count is 5432` and, once WiFi is up,
`WiFi connected, OTA ready at <IP>`. If the board doesn't show up at all,
the USB cable may be charge-only, or the USB-serial chip (CH340/CP2102)
needs a driver.

The first start stores `INITIAL_SHOT_COUNT` as the shot count. Set it to
your machine's count before the first flash, or correct it later on the
web page.

> If the ESP gets its power from the coffee machine, unplug it there while
> it's on USB, so it isn't powered from two sides at once.

### 4. Later Updates over WiFi

```bash
arduino-cli board list    # the ESP shows up as a network port with its IP
arduino-cli compile -b esp8266:esp8266:nodemcuv2 timer
arduino-cli upload -b esp8266:esp8266:nodemcuv2 -p <ESP IP> --protocol network \
  --upload-field password=<your OTA password> timer
```

In the Arduino IDE, pick `marax-timer` under *Tools > Port*. Updates keep
the stored shot count, last shot time, warm-up time and brew range.

> **macOS firewall:** if the upload authenticates and then fails with
> `No response from device`, the firewall blocked the ESP's connection back
> to your Mac. Allow incoming connections for the Python that ships with the
> ESP8266 core (`~/Library/Arduino15/packages/esp8266/tools/python3/*/python3`).

---

## Configuration

Everything lives in constants at the top of
[`timer/timer.ino`](timer/timer.ino). The ones you're most likely to change:

| Setting | Default | What it does |
|---|---|---|
| `TARGET_SHOT_MIN` / `TARGET_SHOT_MAX` | 25 / 35 s | Target zone markers on the brew bar |
| `PROGRESS_BAR_SECONDS` | 40 s | Time for a full brew bar |
| `MIN_SHOT_SECONDS` | 20 s | Shorter pump runs don't count as shots |
| `SHOT_HOLD_TIME` | 5 s | Time the brew screen holds the final time after a shot |
| `BREW_SCREEN_DELAY` | 0.5 s | Pump time before the brew screen shows |
| `DEFAULT_BREW_TEMP_MIN` / `DEFAULT_BREW_TEMP_MAX` | 93 / 94 °C | Brew range for READY until it is changed on the web page |
| `TREND_THRESHOLD` | 2 °C | Change per minute that counts as rising |
| `WARMUP_SECONDS` | 30 min | Expected warm-up until a cold start has been measured |
| `WARMUP_SECONDS_MIN` / `WARMUP_SECONDS_MAX` | 15 / 45 min | Measured warm-up times outside this range are not used |
| `WARMUP_COLD_TEMP` | 40 °C | Warm-ups starting below this are measured |
| `warmup::PEAK_TEMP` | 97 °C | Overshoot after switching on (in `warmup.h`) |
| `warmup::SETTLE_AFTER_PEAK` / `SETTLE_NO_PEAK` | 2 / 5 min | Time in the band that ends the warm-up with / without the overshoot |
| `warmup::BAND_GRACE` | 10 s | Shorter dips out of the band don't restart that time |
| `MACHINE_OFF_TIMEOUT` | 20 s | Data gap that counts as switching off; shorter gaps don't interrupt the warm-up |
| `SCREENSAVER_TIMEOUT` | 15 min | Time without pump activity until the dimmed screensaver |
| `SCREENSAVER_WAKE_SECONDS` | 10 s | Shorter pump runs during the screensaver wake it only for `SCREENSAVER_SHORT_TIMEOUT` |
| `SCREENSAVER_SHORT_TIMEOUT` | 5 min | Time until the screensaver returns after such a short run |
| `DISPLAY_OFF_TIMEOUT` | 10 min | Time without machine data until the display switches off |
| `INITIAL_SHOT_COUNT` | 5432 | Shot count on the very first start |
| `HOSTNAME` | `marax-timer` | Network name for the web page and OTA |

---

## Web API

The web page uses a small JSON API, handy for scripts or a home automation
setup:

| Endpoint | Returns |
|---|---|
| `GET /api/status` | Status, temperatures, heater, mode, pump and brew time, last shot, shot counts, warm-up progress |
| `GET /api/history` | Coffee and steam temperature every 10 s for the last hour (oldest first, `0` = no data) and the recent shots |
| `POST /api/shot-count` | Sets the shot count; form fields `count` and `password` (the OTA password) |
| `POST /api/brew-range` | Sets the brew range in °C; form fields `min`, `max` and `password` |

```bash
curl http://marax-timer.local/api/status
```

The API is plain HTTP on your local network. Only the settings need the
password.

---

## Project Structure

```
timer/
  timer.ino            Firmware: serial parsing, status, warm-up, shot timer,
                       display, storage, web server and OTA
  web.h                The web page, a single self-contained HTML file
  secrets.h.example    Template for WiFi and OTA credentials (copy to secrets.h)
docs/
  render_screens.py    Draws the OLED sketches below from the display's font
  screens/             OLED sketches (SVG)
  screenshots/         Web page screenshots
pinout.xlsx            ESP8266 pin planning
```

The OLED sketches are drawn pixel for pixel with the display's own 5×7
font. After changing the layout, update `docs/render_screens.py` to match
and run:

```bash
python3 docs/render_screens.py ~/Documents/Arduino/libraries/Adafruit_GFX_Library/glcdfont.c
```

---

## Credits

Based on [alexrus/marax_timer](https://github.com/alexrus/marax_timer).

---

<div align="center">
  <sub>
    Built with the <a href="https://github.com/esp8266/Arduino">ESP8266 Arduino core</a> and
    <a href="https://github.com/adafruit/Adafruit_SSD1306">Adafruit SSD1306</a>.
  </sub>
</div>
