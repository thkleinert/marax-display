# MaraX timer

Shows brew time, shot count, heat exchanger and steam temperature, mode and heating state of a Lelit MaraX on a 128x64 SSD1306 OLED, using an ESP8266 (NodeMCU).

Based on https://github.com/alexrus/marax_timer.

## Setup

1. Install the ESP8266 board package and the libraries *Adafruit SSD1306* and *Adafruit GFX* (Arduino Library Manager).
2. Copy `timer/secrets.h.example` to `timer/secrets.h` and fill in WiFi and OTA credentials.
3. Flash `timer/timer.ino` once via USB.

## Updates over WiFi

After the first USB flash, the ESP shows up in the Arduino IDE under *Tools > Port* as `marax-timer` (network port) when it is in the same WiFi. Select it and upload as usual; the IDE asks for the OTA password from `secrets.h`. WiFi is only used for this, the timer works without it.

## Shot count and warm-up

The shot count, the last shot time and the warm-up time are stored in the ESP's flash and survive power loss and updates (as long as *Tools > Erase Flash* is set to *Only Sketch*). On first start the shot count is initialized with `INITIAL_SHOT_COUNT` in `timer.ino`. To set a different value later, change `INITIAL_SHOT_COUNT` and upload once with *Tools > Erase Flash: All Flash Contents*.

After switching on, the status line shows the time left until the machine is ready and a progress bar. The expected time is the measured duration of the last cold start (hx temperature below `WARMUP_COLD_TEMP`), `WARMUP_SECONDS` until one has been measured.
