# MaraX timer

Shows brew time, shot count, heat exchanger and steam temperature, mode and heating state of a Lelit MaraX on a 128x64 SSD1306 OLED, using an ESP8266 (NodeMCU).

Based on https://github.com/alexrus/marax_timer.

## Wiring

| NodeMCU | GPIO | Connected to |
|---|---|---|
| D5 | 14 | machine serial TX |
| D6 | 12 | machine serial RX |
| D7 | 13 | reed switch on the pump (other side to GND) |
| D2 | 4 | display SDA |
| D3 | 0 | display SCL |

## Setup

1. Install the ESP8266 board package and the libraries *Adafruit SSD1306* and *Adafruit GFX* (Arduino Library Manager).
2. Copy `timer/secrets.h.example` to `timer/secrets.h` and fill in WiFi and OTA credentials.
3. Flash `timer/timer.ino` once via USB.

## Updates over WiFi

After the first USB flash, the ESP shows up in the Arduino IDE under *Tools > Port* as `marax-timer` (network port) when it is in the same WiFi. Select it and upload as usual; the IDE asks for the OTA password from `secrets.h`. WiFi is only used for this, the timer works without it.

## Shot count

The shot count is stored in the ESP's flash and survives power loss and updates (as long as *Tools > Erase Flash* is set to *Only Sketch*). On first start it is initialized with `INITIAL_SHOT_COUNT` in `timer.ino`. To set a different value later, change `INITIAL_SHOT_COUNT` and upload once with *Tools > Erase Flash: All Flash Contents*.
