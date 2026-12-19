# Changelog

What changed in each release. Versions follow [semantic versioning](https://semver.org):
a new feature raises the minor number, a fix the patch number. The releases and their
notes are on [GitHub](https://github.com/thkleinert/marax-display/releases).

## Unreleased

## [2.1.1] - 2026-12-19

### Changed
- REFILL WATER takes the whole screen again, with nothing but what to do.
- While settling or preparing, the coffee card is tinted like the status, so it differs
  from READY at a glance.

## [2.1.0] - 2026-12-19

### Added
- REFILL WATER: when the heater stays off for 20 s while steam is 1 °C or more below its
  target (not while the pump runs), the display asks for water (`NO WATER` in the API).
  After the refill it goes back to its usual screens and the screensaver waits 15
  minutes. A warm-up without water isn't used to learn the warm-up time.

### Changed
- Settling, preparing and refill water show on Ready's coffee card instead of a screen of
  their own: the temperature large and what it's doing, with the bean and its recipes
  still usable on the right. Settling after a shot or a refill names the steam when that's
  what it waits for.

## [2.0.0] - 2026-12-18

The display moves to a 4.3" 800×480 ESP32-P4 touch display (Guition JC4880P443C) and
replaces the ESP8266 and OLED of v1.

### Machine status
- READY when the coffee temperature is in the brew range (93–94 °C by default) and no
  longer rising
- Warm-up countdown from the warm-up time learned on earlier cold starts, with the
  temperature curve; READY shows for 15 minutes after it before the screensaver
- SETTLING after a shot, a flush or a refill, in orange above the brew range and blue
  below it
- Optional steam minimum: FLUSH FIRST before the first shot, then PREPARING right after
  the flush until coffee and steam are both ready

### Shots
- Shot timer from a reed switch on the pump, live against the recipe's target zone
- Each shot judged against the recipe, with a suggested grind setting, saved to the
  recipe with one tap
- Shot count, today's shots and the recent shots, kept across restarts and power cuts

### Beans and recipes
- The bean being ground with its recipes on the Ready screen, from
  [Open Beans](https://github.com/thkleinert/open-beans) or stored on the display itself
- Widgets on the right half of Ready: the bean, the recent shots, or a clock

### Display and network
- Screensaver after 15 minutes, dark when the machine is off, three brightness levels
- A live web page at `http://marax-display.local` with settings and an hour of history,
  and a JSON API
- Firmware updates over WiFi; no cloud, no app

## [1.0.0] - 2026-11-30

The first version: a shot timer for the Lelit Mara X on an ESP8266 (NodeMCU) with a
128×64 OLED. Same commit as the tag `esp8266-oled`.

- Reads the machine's serial line: coffee (heat exchanger) and steam temperature, heater,
  coffee or steam priority
- Times every shot from a reed switch on the pump and counts them
- Tells when the machine is ready, and counts down the warm-up
- A small web page with the same data

[2.1.1]: https://github.com/thkleinert/marax-display/releases/tag/v2.1.1
[2.1.0]: https://github.com/thkleinert/marax-display/releases/tag/v2.1.0
[2.0.0]: https://github.com/thkleinert/marax-display/releases/tag/v2.0.0
[1.0.0]: https://github.com/thkleinert/marax-display/releases/tag/v1.0.0
