# MaraX Display

A shot timer and status display for the Lelit Mara X, on a 4.3" 800×480 ESP32-P4 touch
display. It reads the machine's serial line for the coffee and steam temperatures, tells
you when the heat exchanger has settled in the brew range, counts down the warm-up after
switching on, and times every shot from a reed switch on the pump. It also shows the
bean you're grinding with its recipes, judges each shot against the recipe and suggests
the next grind setting. Over WiFi it serves a small live web page and takes firmware
updates. No cloud, no app.

The beans come from one of two places:

- **[Open Beans][open-beans]**, a separate open-source coffee tracker for single dosers
  by the same author. It keeps every open bag with a photo and one recipe (dose, yield,
  grind, time) per brew style, runs serverless on Cloudflare's free tier, and installs
  on a phone like an app. Connected to it, the display shows the bag photos, saves
  recipe changes back, and can scan a new bag's label with its camera.
- **The display itself**, if you don't run [Open Beans][open-beans]: up to 12 bags with
  their recipes, added on the display's web page, without photos or scanning.

[open-beans]: https://github.com/thkleinert/open-beans

<p align="center">
  <img src="docs/display/ready-photo.png" width="440" alt="Ready: coffee 93 °C in the brew range, steam, last shot and shots today; on the right the picked bean with its photo and the Espresso Double recipe" />&nbsp;
  <img src="docs/display/shot-slow.png" width="440" alt="Shot done: 33.1 s, 5.1 s slower than the 28 s recipe, with the last shots and a suggestion to grind one step coarser" />
</p>

The first version ran on an ESP8266 with a 128×64 OLED; it lives on at the git tag
[`esp8266-oled`](https://github.com/thkleinert/marax-display/tree/esp8266-oled).

## Contents

- [The Screens](#the-screens)
  - [Widgets](#widgets)
- [How It Works](#how-it-works)
- [Hardware](#hardware)
- [Wiring](#wiring)
  - [Connecting to the Machine](#connecting-to-the-machine)
  - [The Reed Switch](#the-reed-switch)
  - [Building the Divider into the Cable](#building-the-divider-into-the-cable)
- [Setup](#setup)
- [Beans and Recipes](#beans-and-recipes)
- [Web Page and API](#web-page-and-api)
- [Simulator and Tests](#simulator-and-tests)
- [Project Layout](#project-layout)
- [Credits and Licenses](#credits-and-licenses)

## The Screens

**Ready** shows the coffee (heat exchanger) temperature against the brew range, steam,
the last shot and today's shots, and next to it the bean you're grinding, with its bag
photo and the recipe's dose, yield, grind and time. Tap a recipe to switch to it. The
right half can show [the shots or the clock](#widgets) instead.
**Shot done** judges the shot against the recipe's target time and, when it ran fast or
slow, suggests a grind setting, saved back to the recipe with one tap. It stays for 30
seconds.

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

**Which bean are you grinding?** opens with a tap on the bean and lists the open bags.
Tap one, and Ready shows its recipes. **Adjust recipe** changes dose, yield, grind and
time in the steps the recipe's template allows (for beans stored on the display: 0.1 g,
0.5 g, 0.5 and 1 s), and saves them to [Open Beans][open-beans] or the display.

<p align="center">
  <img src="docs/display/scan-preview.png" width="440" alt="Scan a new bag: the camera's live picture in a portrait frame, what to do, Cancel and Take photo" />&nbsp;
  <img src="docs/display/scan-result.png" width="440" alt="Found on the label: the brand and name Open Beans read, with the roaster's photo, Cancel, Retake and Add bag" />
</p>

**Scan a new bag**, the last card on the picker with [Open Beans][open-beans], shows
the camera's live picture: hold the bag's label up to the screen and take a photo.
[Open Beans][open-beans] reads brand and name from it and looks for the roaster's photo
(up to two and a half minutes), and **Add bag** adds it as an open bag there and picks it
here.

<p align="center">
  <img src="docs/display/settling.png" width="440" alt="Settling: coffee 98 °C in orange, above the brew range, on the coffee card next to the bean" />&nbsp;
  <img src="docs/display/screensaver.png" width="440" alt="Screensaver: a glowing coffee bean, the clock, the last shot and today's count" />
</p>

While something holds the next shot back, the coffee card on Ready is tinted like the
status and shows only the temperature, large, and what it's doing; the bean and its
recipes stay on the right: **Settling** after a shot or steaming (orange above the brew
range, blue below it, plain within it, and the steam on the line below while settling
waits for it), and **Preparing** after the flush that [FLUSH FIRST](#how-it-works) asks
for, until coffee and steam are both ready, with the steam on the line below the coffee
temperature. Once READY, the card is plain again and has its tiles back. **Refill
water**, when the machine has stopped heating because its tank ran dry, takes the whole
screen until the tank is back.
After 15 minutes without the pump or a
tap, the screensaver dims the display (never during the warm-up or while the tank needs a
refill, and only 15 minutes after either ends, so READY shows first); after 10 minutes without data from the machine,
it goes dark, and it comes back on its own when the machine does. The BOOT button on the
side steps the brightness through 100, 60 and 30 %.

<p align="center">
  <img src="docs/display/ready-local.png" width="440" alt="Ready with a bean stored on the display: the bag in its colour instead of a photo, the Espresso Double recipe" />&nbsp;
  <img src="docs/display/ready-no-beans.png" width="440" alt="Ready without beans yet: the coffee temperature across the whole width, the 25–35 s target zone, and where to add beans: http://marax-display.local" />
</p>

**Without [Open Beans][open-beans]** the beans and recipes are stored on the display and
added on its web page. They work the same, without bag photos (the bag shows in a
colour, on Ready and in the picker) and without scanning. Until the first bag is added,
Ready (with the widget on Automatic or Bean) gives the coffee card the whole width and
shows the 25–35 s target zone and the web page's address. See
[Beans and Recipes](#beans-and-recipes).

The pictures come from the [simulator](#simulator-and-tests), with drawn stand-ins for
the bag photos.

### Widgets

<p align="center">
  <img src="docs/display/ready-shots.png" width="440" alt="Ready with the Shots widget: 6 shots today, the last six as bars against the recipe's target zone, the last shot 28 s twelve minutes ago, the average 28.2 s and the machine's count" />&nbsp;
  <img src="docs/display/ready-clock.png" width="440" alt="Ready with the Clock widget: 07:42, Monday, 7 December 2026" />
</p>

The right half of Ready is a widget; the left half, the machine, stays. **Bean** is the
bean card above. **Shots** shows how many shots today, the recent ones (up to eight) as
bars against the target zone, the last shot and how long ago it was, their average and
the machine's count. **Clock** shows the time and the date, large. Choose one on the web
page under **Settings**, or swipe sideways across the right half to step through them
(Bean, Shots, Clock and round again; also over the web page's address while there are no
beans yet). Until one is chosen, it's Bean. The recent shots are kept in flash
with the time they ended, so the bars, the average and how long ago survive a restart and
a power cut. A shot whose time isn't known shows *earlier* instead of how long ago: one
from before a restart while the clock isn't set yet, or one pulled before the clock was
ever set and followed by a restart before it was. Brewing and Shot done
show the recipe whichever widget is chosen.

The clock comes from the network (NTP, `pool.ntp.org`), in the time zone set on the web
page (Central European time by default). Until the display has the time, Shots counts
the shots since the display started (**SINCE START**) instead of today's, and Clock shows a
dash.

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
| **HEATING** | during the warm-up, until the coffee temperature has overshot; and for the first few readings after switching on, below the brew range, until they decide on a warm-up |
| **SETTLING** | once warm: outside the brew range, above or below it, or, on its way to READY, still rising by 2 °C or more over the last minute (or less than a minute of data yet). Once READY, a slow climb within the range keeps it READY; only leaving the range ends it. After a shot, a flush or a boiler refill the heat exchanger overshoots, falls back and may dip below the range before it finds back; that's settling, not heating (`COOLING` on the web page) |
| **READY** | in the brew range (93–94 °C by default) and no longer rising when it got there |
| **FLUSH FIRST** | what would be READY, but steam is below the steam minimum and the pump hasn't run in the last 3 minutes; off by default |
| **PREPARING** | after the flush FLUSH FIRST asked for, until coffee and steam are both ready (at most 3 minutes) |
| **REFILL WATER** | the heater stays off for 20 s while steam is 1 °C or more below its target (not while the pump runs): the machine stops heating when its tank runs dry. Ends as soon as the heater comes on again or steam is back near its target; then the screensaver waits 15 minutes (`NO WATER` on the web page) |
| **NO DATA** | no valid line from the machine |

A short flush before the first shot heats the steam boiler, which makes the first and
second shots more alike. To be reminded of it, set a **steam minimum** on the web page
(100–150 °C; empty or 0 turns it off). While steam is below it, Ready shows **FLUSH
FIRST** instead of READY, with the steam temperature in amber; once steam has reached
it, READY, with steam in green. Off, Ready looks as before. A flush at FLUSH
FIRST (the pump running for a second or more) shows at once: the machine starts heating
the steam boiler right away, so the display switches to **PREPARING**: the coffee card
shows the coffee temperature large on its scale, as while settling, and the steam on the
line below it,
each amber on its way and green once there.
When steam has reached its minimum and the coffee temperature is back in the brew range
and steady, usually within a minute, it's READY. If that takes longer than 3 minutes, FLUSH FIRST or
SETTLING says what's still missing. A boiler refill also runs the pump, and the display
can't tell it from a flush. After a shot, steam below its minimum shows as SETTLING for
those 3 minutes, not FLUSH FIRST, with the steam on the line below the coffee temperature.

<p align="center">
  <img src="docs/display/ready-flush.png" width="440" alt="Flush first: coffee 93 °C in the brew range, steam 112 °C in amber, below the 120 °C steam minimum" />&nbsp;
  <img src="docs/display/preparing-steam.png" width="440" alt="Preparing after the flush: coffee 93 °C in green in the brew range, below it steam 118 °C, heating to 120 °C, in amber" />
</p>

<p align="center">
  <img src="docs/display/no-water.png" width="440" alt="Refill water: the whole screen asks to refill the water tank, the machine stopped heating" />
</p>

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

The shot count, the last shot, the recent shots, the learned warm-up time, the brew range, the steam
minimum, the picked bean, the brightness, the widget and the time zone are kept in flash
and survive power cuts and updates.

## Hardware

Prices are rough, in euros, from the usual online shops; small parts often come only in
packs.

| Part | Qty | For | Price&nbsp;(€) |
|---|:-:|---|--:|
| **Guition JC4880P443C**, `_I_W_Y` variant | 1 | the display | 40 |
| USB-C power supply (5 V, 2 A or more) and cable | 1 | power | 10 |
| Reed switch, **normally open** | 1 | pump detection | 1 |
| Resistors, ¼ W: 1 kΩ and 2 kΩ | 1 each | the divider on the machine's TX line | 1 |
| Dupont jumper wires, female–female | ~15 | the cable, and measuring the machine's pins | 3 |
| Male pin header strip, 2.54 mm | 1 | joining wires, the [divider in the cable](#building-the-divider-into-the-cable) | 1 |
| Heat shrink tubing, 2:1, 4.8 mm and 12.7 mm | 1 set | covering the joints | 5 |

- **The display:** an ESP32-P4 with 16 MB flash and 32 MB PSRAM, a 4.3" 480×800 IPS
  panel (ST7701S, MIPI-DSI) with GT911 touch, an ESP32-C6 for WiFi, and an OV02C10
  camera, used only for scanning bags into [Open Beans][open-beans]. The firmware shows
  its screens landscape.
- **The reed switch** must be normally open. GPIO50 has the internal pull-up, and a
  closed switch (low) means the pump runs, so a normally closed one would read as a pump
  that never stops.
- **The heat shrink:** 4.8 mm over each joint, 12.7 mm as an outer tube over the whole
  joint.

Optional, for mounting and tidying up:

| Part | Qty | For | Price&nbsp;(€) |
|---|:-:|---|--:|
| M2 standoffs, male–female, 10–15 mm | 4 | spacing the display off the wall | 3 |
| M2 × 5 mm screws and M2 washers | 4 each | fixing the hanger plates to the standoffs | 2 |
| Keyhole hanger plates | 2 | hanging it on two nails | 2 |
| Small rubber bumpers | 2 | the lower standoffs, so they don't mark the wall | 2 |
| Self-closing braided cable sleeve, 8–10 mm | 1 m | bundling the wires | 4 |

The display's mounting holes take M2 screws; a standoff's male stud must not be longer
than the thread of the screws that came with it.

Tools: a soldering iron, solder and a multimeter.

More about the board (pins, buttons, camera): [`timer-p4/README.md`](timer-p4/README.md#the-board).

## Wiring

Everything goes to the 2×13 header **JP1** on the back of the display. Pin 1 is at the
end above the two USB-C ports; the odd pins form the row towards the middle of the board.

| JP1 pin | Signal | Connected to |
|---|---|---|
| 1 | 3V3 | nothing |
| 2 | 5V | nothing: **don't connect the machine's lines here** |
| 5 | GND | machine GND and the divider's 2 kΩ |
| 6 | GND | the reed switch's other side (or join it to the machine's GND wire instead) |
| 7 | GPIO52 | machine TX, through the 1 kΩ / 2 kΩ divider |
| 9 | GPIO51 | optional, usually left free: machine RX (3.3 V is enough for it), only if reliably identified |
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

### Connecting to the Machine

The Mara X's serial port is a 6-pin connector on the Gicar control unit, on the underside
of the machine (a Home Barista report calls it CN10); you reach it by taking off the
bottom plate. It runs at 9600 baud.

Only GND and the machine's TX are needed: the machine sends its status about once a
second by itself. The machine's RX is optional. The display uses it only to send XON
after 5 s without data, asking the machine to start sending again; without it, a machine
that has gone quiet stays quiet until it starts again by itself. A voltmeter can't tell
RX apart from a supply pin: an idle RX input on a 5 V controller usually sits at a steady
5 V too. So leave RX unconnected unless you have a reliable identification, such as a
pinout confirmed for your exact controller version; the display works without it.

**The pinout isn't settled.** The sources disagree, and the Mara X V1 and V2 may differ:

- [alexrus/marax_timer](https://github.com/alexrus/marax_timer): pin 3 is the machine's
  RX, pin 4 its TX; swap them if it doesn't work.
- A [Home Barista report](https://www.home-barista.com/repairs/lelit-mara-x-esp32-monitor-mod-tx-signal-too-weak-0-0-5v-instead-0-5v-t103616.html)
  measured pin 3 as TX and pin 4 as GND. As its title says, TX there swung only
  0–0.5 V instead of 0–5 V, so a weak TX has been seen on that machine. Through the
  1 kΩ / 2 kΩ divider, 0–0.5 V becomes about 0–0.33 V, which the display can't read. But a
  V2 sends inverted, so its TX idles near 0 V and a multimeter shows only a small wobble
  on a healthy line too. Let `/diag` decide: its "Machine serial" section shows the level
  changes and the valid and damaged lines received on each pin; valid lines mean it works.
- A [Home Assistant thread](https://community.home-assistant.io/t/home-assistant-integration-for-lelit-marax-with-esphome/530847)
  says the older pinouts don't match the V2 unit; its poster measured a V2, counting from
  the wall side, as pin 3 TX and pin 4 GND, which agrees with the Home Barista report.
- [Jerey/mara-x-meter](https://github.com/Jerey/mara-x-meter) has a photo of the
  connector.

The sources may also count the pins from different ends. So measure before connecting
anything:

1. Unplug the machine from the mains, then take off the bottom plate.
2. Push a female Dupont lead onto each of the six pins, label them 1–6, route them out
   of the machine and put the bottom plate back on. Don't trap the leads under the plate
   or its feet, and keep their free ends apart: two ends touching can short a supply.
3. Plug it in, switch it on, and measure at the free ends of the leads (DC volts),
   touching one lead end at a time. Never probe inside the open machine while it is
   plugged in.
   - GND: put the black probe on a candidate lead's free end. It is GND when no other pin reads
     negative against it, the supply pins read a steady ~5 V or ~12 V, and TX
     fluctuates. Continuity to the chassis may help, but the control unit's ground
     needn't be tied to it: if nothing beeps against the chassis, don't guess. Check that
     what you find matches the sources above.
   - TX is the pin whose voltage keeps fluctuating against GND, as the machine sends a
     line about once a second.
   - A pin that sits at a steady 5 V or 12 V is a supply, or possibly RX: never connect
     it to the display.
4. Unplug the machine again before changing anything.

The Mara X is a mains appliance with a boiler: opening it and connecting anything to it
is at your own risk.

### The Reed Switch

Glue the reed switch onto the housing of the vibration pump, so the pump's magnetic field
closes it while it runs. One end goes to JP1 pin 11 (GPIO50), the other to GND: join it
to the machine's GND wire at the machine end, so the cable needs three wires (GND, TX,
reed), four with RX; or run it as a separate wire to JP1 pin 6. Check on
`http://marax-display.local/diag` that it closes with the pump and opens again after;
move it along the housing if it doesn't.

### Building the Divider into the Cable

Instead of a board, the divider can sit inline at the joint between the wires from the
machine and the wires to the display, built from single header pins whose long side
plugs into a female Dupont end:

```
 from the machine                                    to the display (JP1)

 TX  ──────────[ pin A ]──[ 1 kΩ ]──┬──[ pin B ]────────── pin 7 (GPIO52)
                                    │
                                 [ 2 kΩ ]
                                    │
 GND ──────────[ pin  ]═════════════╧═══[ pin  ]────────── pin 5 (GND)
              two pins bridged: machine GND and the display cable's GND
```

Pin A goes into the machine's TX wire, pin B into the wire to JP1 pin 7. Solder the 1 kΩ
between the short sides of A and B, and the 2 kΩ from B to the GND joint: two pins
soldered together, one for the machine's GND, one for the display cable's GND. Put
4.8 mm heat shrink over each joint and a 12.7 mm tube over the whole thing.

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
the settings and beans on the web page. Set `OPEN_BEANS_URL` and `OPEN_BEANS_TOKEN`, or
leave both empty to keep the beans [on the display](#beans-and-recipes). `WIFI_COUNTRY` and `TIMEZONE`
are optional; `TIMEZONE` is the clock's time zone until one is set on the web page. `secrets.h` is ignored by git; never commit it.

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

## Beans and Recipes

The bean picker, the recipes on Ready and while brewing, the grind suggestion and the
recipe editor take their beans from one of two sources, chosen when the firmware is
built:

**[Open Beans][open-beans]**, the coffee tracker described
[at the top](#marax-display), which you host yourself. With it, the display polls the
open bags and their recipes every minute, shows the bag photos, saves edited recipes and
taken grind suggestions, and adds bags scanned with the camera. Set `OPEN_BEANS_URL` to
your instance and `OPEN_BEANS_TOKEN` to its `DISPLAY_TOKEN` (see
[Open Beans' README][open-beans], "Connect an Espresso Machine Display").

**Stored on the display.** With `OPEN_BEANS_URL` empty (`""`), the display makes no
requests to [Open Beans][open-beans] and keeps the beans itself: up to 12 bags, each with a roaster
(optional), a name and up to 6 recipes of a name, dose (3–60 g), yield (5–1000 g), grind
setting (0–100) and time (5–600 s). Names take the characters the display's fonts draw:
ASCII, Latin-1 (umlauts and accents) and a few typographic marks such as – and ’. Add, rename and delete them under **Beans** on the
web page (with the OTA password), or through the [API](#web-page-and-api). The display's
recipe editor and the grind suggestion save to them too. They live in a file on the
flash's `storage` partition and survive restarts and updates; a file that doesn't read
back is kept as `beans.bad` beside it rather than overwritten. There are no bag photos and
no scanning: the camera stays off and `/camera.jpg` isn't served. Until a bag is added,
every shot is timed against the 25–35 s default zone.

With either source, **Beans** on the web page lists the bags and recipes and picks one
for the display (**Use**).

## Web Page and API

Open **http://marax-display.local** on any device in the same WiFi. The page updates
every second: status, temperatures, steam target, coffee or steam priority, the warm-up
progress, a live shot timer, and a chart of the last hour with every shot marked. It's a
single self-contained page with light and dark mode and no external requests.
**Settings** sets the brew range, the [steam minimum](#how-it-works) (for a flush before
the first shot, off by default), the shot count, the [widget](#widgets) next to the
temperatures and the clock's time zone, as a POSIX TZ string such as
`CET-1CEST,M3.5.0,M10.5.0/3` (Central European time, the default) or `GMT0BST,M3.5.0/1,M10.5.0`;
left empty, it goes back to the default.

<p align="center">
  <img src="docs/screenshots/web-ready.png" width="260" alt="Web page with temperatures, last shot, shot count and an hour of temperature history" />&nbsp;
  <img src="docs/screenshots/web-brew.png" width="260" alt="Web page during a shot, with a live timer and target zone" />&nbsp;
  <img src="docs/screenshots/web-warmup.png" width="260" alt="Web page during warm-up with time left" />
</p>

Reading, no password needed:

| Endpoint | Returns |
|---|---|
| `GET /api/status` | status (`READY`, `FLUSH FIRST`, `PREPARING`, `HEATING`, `COOLING` for settling, `NO WATER`, or `NO DATA`), temperatures, heater, mode, pump and brew time, last shot, shot counts, warm-up progress, brew range and steam minimum (`steamTempMin`, `0` = off) |
| `GET /api/history` | coffee and steam temperature every 10 s for the last hour (oldest first, `0` = no data) and the recent shots |
| `GET /api/settings` | the widget shown and the one set (`auto` until one is), the widgets, the time zone and its default, the local time (`null` until known) |
| `GET /api/beans` | the bags and their recipes, the picked one, the source (`local` or `open-beans`), and for `local` the limits |
| `GET /diag` | plain-text diagnostics: version, serial line, reed switch, bean source, camera |

Changing, as form fields, each with `password` (the OTA password):

| Endpoint | Fields | Does |
|---|---|---|
| `POST /api/shot-count` | `count` | sets the shot count |
| `POST /api/brew-range` | `min`, `max`, `steam_min` | sets the brew range and/or the steam minimum in °C (`steam_min` 100–150, empty or `0` for off) |
| `POST /api/settings` | `widget`, `timezone` | sets the widget (`auto`, `bean`, `shots` or `clock`) and/or the time zone (a POSIX TZ string, empty for the default) |
| `POST /api/beans/pick` | `bean`, `recipe` | picks a bag for the display, with a recipe or else its first |
| `POST /api/beans` | `roaster`, `name`, `id` | adds a bag, or renames the bag `id` ¹ |
| `POST /api/beans/delete` | `id` | deletes a bag and its recipes ¹ |
| `POST /api/recipes` | `bean`, `name`, `dose`, `yield`, `grind`, `time`, `id` | adds a recipe to the bag `bean`, or changes the recipe `id` ¹ |
| `POST /api/recipes/delete` | `id` | deletes a recipe ¹ |

¹ Only with the beans stored on the display.

With the `X-OTA-Password` header:

| Endpoint | Does |
|---|---|
| `GET /camera.jpg` | takes a 1920×1080 still with the camera; only with [Open Beans][open-beans] set up |
| `POST /ota` | installs a new firmware build |

```bash
curl http://marax-display.local/api/status
curl -H "X-OTA-Password: <OTA_PASSWORD>" -o still.jpg http://marax-display.local/camera.jpg
curl -d widget=clock --data-urlencode timezone=GMT0BST,M3.5.0/1,M10.5.0 --data-urlencode password=<OTA_PASSWORD> \
  http://marax-display.local/api/settings
curl --data-urlencode roaster=Röstwerk --data-urlencode "name=Ethiopia Guji" --data-urlencode password=<OTA_PASSWORD> \
  http://marax-display.local/api/beans
curl --data-urlencode "name=Espresso Double" -d bean=1 -d dose=18 -d yield=36 -d grind=12 -d time=28 \
  --data-urlencode password=<OTA_PASSWORD> http://marax-display.local/api/recipes
```

The bean changes answer `409` with [Open Beans][open-beans] as the source, `400` with a sentence saying
why when a value doesn't fit, `500` when the display can't store them (see `/diag`), and
`202` when the change is made but the display takes a few seconds longer to show it.

Everything is plain HTTP on your local network. The settings, bean changes, updates and
camera stills need the OTA password (it travels unencrypted, like everything else here). A wrong or
missing one gets `403` from the settings and bean forms and `401` from `/ota` and
`/camera.jpg`; a widget, time zone or temperature the display doesn't take gets `400`. The page,
`/api/status`, `/api/history`, `GET /api/settings`, `/api/beans` and `/diag` need none.
`/diag` shows the firmware version and uptime, what arrives on the serial line and the
reed switch, the button and I2C bus, how the last [Open Beans][open-beans] sync, camera
still and scan went (or the beans stored on the display and their storage), and free
memory; it shows no passwords, tokens, WiFi details or the [Open Beans][open-beans]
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
  picker-photos editor-changed settling screensaver scan-preview scan-result \
  ready-local ready-no-beans ready-shots ready-clock ready-flush preparing-steam no-water
```

The logic without hardware is tested with plain g++, from the repository root:

```bash
g++ -std=c++17 -I timer-p4/src test/machine_test.cpp -o /tmp/machine_test && /tmp/machine_test
g++ -std=c++17 -I timer-p4/src test/warmup_test.cpp -o /tmp/warmup_test && /tmp/warmup_test
g++ -std=c++17 -I timer-p4/src test/shot_rules_test.cpp timer-p4/src/shot_rules.c -o /tmp/shot_rules_test && /tmp/shot_rules_test
g++ -std=c++17 -I timer-p4/src/ui test/ui_format_test.cpp timer-p4/src/ui/ui_format.c -o /tmp/ui_format_test && /tmp/ui_format_test
g++ -std=c++17 -I timer-p4/src test/local_beans_test.cpp timer-p4/src/local_beans.c -o /tmp/local_beans_test && /tmp/local_beans_test
g++ -std=c++17 -I timer-p4/src test/posix_tz_test.cpp timer-p4/src/posix_tz.c -o /tmp/posix_tz_test && /tmp/posix_tz_test
g++ -std=c++17 -I timer-p4/src test/day_count_test.cpp -o /tmp/day_count_test && /tmp/day_count_test
g++ -std=c++17 -I timer-p4/src test/brew_status_test.cpp -o /tmp/brew_status_test && /tmp/brew_status_test
g++ -std=c++17 -I timer-p4/src test/water_test.cpp -o /tmp/water_test && /tmp/water_test
```

They cover the serial-line parser, the end of the warm-up against recorded warm-ups, the
target zone and grind suggestion, the number, time and date formatting, the beans stored
on the display (what the web page may change, and the file they're kept in), the
check of the time zone set on the web page, when today's shot count starts again, and
when the coffee is ready (the brew range and the steam minimum).

## Project Layout

```
timer-p4/        the firmware (ESP-IDF), see timer-p4/README.md
  main/          board, display, network, updates, web page, machine link, timer logic,
                 the bean sources (Open Beans or stored on the display), camera, and
                 app.c, which decides what the screens show
  src/           plain C/C++ shared with the tests: machine.h (serial-line parser),
                 warmup.h (end of the warm-up), shot_rules.* (target zone, grind
                 suggestion), local_beans.* (the beans stored on the display),
                 posix_tz.* (the time zone check), day_count.h (when today's
                 count starts again), brew_status.h (READY or not), water.h
                 (the empty tank)
  src/ui/        the screens and Ready's widgets, plain C on LVGL 9, shared by the
                 firmware and sim/
  secrets.h.example
sim/             renders the screens to PNG on a PC
test/            unit tests, plain g++
tools/           ota-p4.sh (updates over WiFi), bezel.py (README pictures),
                 make-fonts.sh and make-bean.py (generated UI assets)
docs/            the pictures in this README
licenses/        the third-party license texts (see Credits and Licenses)
```

## Credits and Licenses

MaraX Display is released under the [MIT License](LICENSE).

It includes or builds on:

- [LVGL](https://github.com/lvgl/lvgl) 9.6, MIT License
  ([`licenses/LVGL-MIT.txt`](licenses/LVGL-MIT.txt)), for the screens (fetched by the
  ESP-IDF component manager and by `sim/Makefile`, not stored here)
- [esp_littlefs](https://github.com/joltwallet/esp_littlefs) (Copyright 2020 Brian Pugh), MIT
  License ([`licenses/esp_littlefs-MIT.txt`](licenses/esp_littlefs-MIT.txt)), with
  [littlefs](https://github.com/littlefs-project/littlefs) (Copyright (c) 2022, The
  littlefs authors; Copyright (c) 2017, Arm Limited), BSD 3-Clause License
  ([`licenses/littlefs-BSD-3-Clause.txt`](licenses/littlefs-BSD-3-Clause.txt)), for the
  beans stored on the display (fetched by the ESP-IDF component manager)
- [ESP-IDF](https://github.com/espressif/esp-idf) and Espressif's components for the
  panel, touch, WiFi through the C6, mDNS and cJSON (see
  [`timer-p4/main/idf_component.yml`](timer-p4/main/idf_component.yml)), Apache License 2.0
  ([`licenses/Apache-2.0.txt`](licenses/Apache-2.0.txt)); cJSON (Copyright (c) 2009-2017
  Dave Gamble and cJSON contributors), MIT License ([`licenses/cJSON-MIT.txt`](licenses/cJSON-MIT.txt))
- [Space Grotesk](https://github.com/floriankarsten/space-grotesk) (Copyright 2020 The Space
  Grotesk Project Authors) and [Inter](https://github.com/rsms/inter) (Copyright (c) 2016
  The Inter Project Authors), both SIL Open Font License 1.1
  ([`licenses/OFL-SpaceGrotesk.txt`](licenses/OFL-SpaceGrotesk.txt),
  [`licenses/OFL-Inter.txt`](licenses/OFL-Inter.txt)), and [Lucide](https://lucide.dev)
  icons (Copyright (c) 2026 Lucide Icons and Contributors), ISC License, some of them
  derived from Feather (Copyright (c) 2013-present Cole Bemis), MIT License
  ([`licenses/Lucide-ISC-and-Feather-MIT.txt`](licenses/Lucide-ISC-and-Feather-MIT.txt));
  converted to LVGL bitmaps in `timer-p4/src/ui/fonts/` by
  [`tools/make-fonts.sh`](tools/make-fonts.sh)
- The OV02C10 camera's register table in `timer-p4/main/camera.c`, from an unreleased
  version of Espressif's `esp_cam_sensor` driver (Copyright 2024 Espressif Systems
  (Shanghai) CO LTD), Apache License 2.0 ([`licenses/Apache-2.0.txt`](licenses/Apache-2.0.txt))
- The panel's init sequence in `timer-p4/main/board.c`, from ESPHome's
  [`JC4880P443` model](https://github.com/esphome/esphome/blob/dev/esphome/components/mipi_dsi/models/guition.py),
  MIT License (ESPHome's Python code)

The full texts of these licenses are in [`licenses/`](licenses/).

The ESP8266 version this grew from started from
[alexrus/marax_timer](https://github.com/alexrus/marax_timer) (MIT License, Copyright (c)
2020 Alex Rus).
