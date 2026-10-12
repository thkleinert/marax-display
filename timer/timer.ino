// pins (NodeMCU labels in brackets)
const uint8_t PIN_MACHINE_RX = 14; // [D5] connected to TX of the machine
const uint8_t PIN_MACHINE_TX = 12; // [D6] connected to RX of the machine
const uint8_t PIN_PUMP = 13;       // [D7] reed switch, LOW while the pump runs
const uint8_t PIN_OLED_SDA = 4;    // [D2]
const uint8_t PIN_OLED_SCL = 0;    // [D3]

// settings
const unsigned long SCREENSAVER_TIMEOUT = 15UL * 60 * 1000; // ms without pump activity until the screensaver starts
const unsigned long SCREENSAVER_STEP_INTERVAL = 500;        // ms between screensaver movements
const unsigned long DISPLAY_INTERVAL = 100;                 // ms between display refreshes
const unsigned long PUMP_STOP_DELAY = 500;                  // ms the reed switch has to be open before the pump counts as stopped
const unsigned long MACHINE_TIMEOUT = 5000;                 // ms without serial data until the output is requested again
const unsigned long MIN_SHOT_SECONDS = 20;                  // shorter pump runs are flushes, not shots
const unsigned long TARGET_SHOT_MIN = 25;                   // s, start of the target zone on the brew progress bar
const unsigned long TARGET_SHOT_MAX = 35;                   // s, end of the target zone
const unsigned long PROGRESS_BAR_SECONDS = 40;              // s, a full progress bar
const int BREW_TEMP_MIN = 91;                               // °C, hx temperature range in which the machine can be ready
const int BREW_TEMP_MAX = 96;                               // °C
const unsigned long TREND_SAMPLE_INTERVAL = 5000;           // ms between hx temperature samples
const uint8_t TREND_SAMPLES = 13;                           // samples kept, 13 * 5 s covers the last 60 s
const int TREND_THRESHOLD = 2;                              // °C change over 60 s that counts as rising or falling
const unsigned long WARMUP_SECONDS = 20UL * 60;             // s, expected warm-up time until a cold start has been measured
const int WARMUP_COLD_TEMP = 40;                            // °C, warm-ups starting below this hx temperature are measured
const uint32_t INITIAL_SHOT_COUNT = 5432;                   // used only if no shot count is stored on the ESP yet
const char *HOSTNAME = "marax-timer";                       // network name for OTA updates

#include <Adafruit_SSD1306.h> // install via Arduino Library Manager
#include <ArduinoOTA.h>
#include <EEPROM.h>
#include <ESP8266WiFi.h>
#include <SoftwareSerial.h>
#include <Wire.h>
#include "secrets.h" // copy secrets.h.example to secrets.h and fill in your credentials

// latest data from the machine's serial output, e.g. "C1.06,116,124,093,0840,1,0"
struct MachineData {
  char mode;             // 'C' = coffee priority, 'V' = steam (vapour) priority
  int steamTemp;         // °C
  int targetSteamTemp;   // °C
  int hxTemp;            // heat exchanger temperature, °C
  int fastHeatCountdown; // s
  bool heating;          // heating element on
};
MachineData machine;
bool machineDataValid = false;
unsigned long lastMachineDataTime = 0;

// pump and shot state
bool pumpRunning = false;
unsigned long pumpStartTime = 0;
unsigned long pumpLastActiveTime = 0;
unsigned long lastShotSeconds = 0;
uint32_t shotCount = 0;

// warm-up after switching on, its expected duration is the measured duration of the last cold start
bool warmingUp = false;
bool warmupFromCold = false;
unsigned long warmupStartTime = 0;
unsigned long warmupSeconds = WARMUP_SECONDS;

// hx temperature history for the trend, a ring buffer
int hxHistory[TREND_SAMPLES];
uint8_t hxHistoryCount = 0;
uint8_t hxHistoryNext = 0;

enum MachineStatus { NO_DATA, HEATING, COOLING, READY };

unsigned long lastDisplayUpdateTime = 0;

// data persisted in the ESP's flash (EEPROM emulation)
struct StoredData {
  uint32_t magic;
  uint32_t shotCount;
  uint32_t lastShotSeconds; // added in version 2
  uint32_t warmupSeconds;   // added in version 2
};
const uint32_t STORED_MAGIC_V1 = 0x4D415258; // "MARX", version 1 only stored the shot count
const uint32_t STORED_MAGIC = 0x4D525832;    // "MRX2", marks the stored data as initialized

Adafruit_SSD1306 display(128, 64, &Wire, -1);
SoftwareSerial machineSerial(PIN_MACHINE_RX, PIN_MACHINE_TX);

void setup() {
  Serial.begin(9600);        // USB serial for debugging
  machineSerial.begin(9600); // serial output of the MaraX

  pinMode(PIN_PUMP, INPUT_PULLUP);

  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("Display not found.");
  }
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.display();

  loadStoredData();
  setupOta();

  // 0x11 is XON, which asks the machine to (re)start sending its status
  machineSerial.write(0x11);
}

void loop() {
  handleOta();
  readMachineSerial();
  updatePump();
  recordHxTemp();
  updateWarmup();

  if (millis() - lastDisplayUpdateTime >= DISPLAY_INTERVAL) {
    lastDisplayUpdateTime = millis();
    updateDisplay();
  }
}

/*
 * Storage of the shot count, last shot time and warm-up time
 */
void loadStoredData() {
  EEPROM.begin(sizeof(StoredData));
  StoredData stored;
  EEPROM.get(0, stored);
  if (stored.magic == STORED_MAGIC) {
    shotCount = stored.shotCount;
    lastShotSeconds = stored.lastShotSeconds;
    warmupSeconds = stored.warmupSeconds;
  } else {
    // keep the shot count of version 1, everything else starts fresh
    shotCount = stored.magic == STORED_MAGIC_V1 ? stored.shotCount : INITIAL_SHOT_COUNT;
    saveStoredData();
  }
  Serial.println("Shot count is " + String(shotCount));
}

void saveStoredData() {
  StoredData stored = {STORED_MAGIC, shotCount, lastShotSeconds, warmupSeconds};
  EEPROM.put(0, stored);
  if (!EEPROM.commit()) {
    Serial.println("Saving data failed.");
  }
}

/*
 * OTA updates. WiFi connects in the background, so the timer also works without it.
 */
void setupOta() {
  WiFi.persistent(false); // don't write the credentials to flash on every boot
  WiFi.mode(WIFI_STA);
  WiFi.hostname(HOSTNAME);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([]() {
    display.clearDisplay();
    display.setTextSize(2);
    display.setCursor(1, 24);
    display.print("Updating..");
    display.display();
  });
}

void handleOta() {
  static bool otaStarted = false;
  if (WiFi.status() != WL_CONNECTED) {
    return;
  }
  if (!otaStarted) {
    ArduinoOTA.begin();
    otaStarted = true;
    Serial.println("WiFi connected, OTA ready at " + WiFi.localIP().toString());
  }
  ArduinoOTA.handle();
}

/*
 * Machine serial output
 */
void readMachineSerial() {
  static char line[32];
  static uint8_t length = 0;

  while (machineSerial.available()) {
    char c = machineSerial.read();
    lastMachineDataTime = millis();
    if (c == '\n') {
      line[length] = '\0';
      length = 0;
      if (parseMachineLine(line, machine)) {
        machineDataValid = true;
      } else {
        Serial.println("Machine serial output invalid: " + String(line));
      }
    } else if (length < sizeof(line) - 1) {
      line[length++] = c;
    }
  }

  // if the last data is too old, request the machine to output again
  if (millis() - lastMachineDataTime > MACHINE_TIMEOUT) {
    lastMachineDataTime = millis();
    machineDataValid = false;
    Serial.println("Request serial output of the machine.");
    machineSerial.write(0x11);
  }
}

// format: <mode><firmware version>,<steam temp>,<target steam temp>,<hx temp>,<fast heat countdown>,<heating>[,...]
bool parseMachineLine(const char *line, MachineData &data) {
  MachineData parsed;
  int heating;
  int fields = sscanf(line, "%c%*[^,],%d,%d,%d,%d,%d", &parsed.mode, &parsed.steamTemp,
                      &parsed.targetSteamTemp, &parsed.hxTemp, &parsed.fastHeatCountdown, &heating);
  if (fields != 6) {
    return false;
  }
  parsed.heating = heating == 1;
  data = parsed;
  return true;
}

/*
 * Pump and shot detection
 */
void updatePump() {
  unsigned long now = millis();
  bool pumpActive = digitalRead(PIN_PUMP) == LOW;

  if (pumpActive) {
    pumpLastActiveTime = now;
    if (!pumpRunning) {
      pumpRunning = true;
      pumpStartTime = now;
      Serial.println("Pump started.");
    }
  } else if (pumpRunning && now - pumpLastActiveTime > PUMP_STOP_DELAY) {
    pumpRunning = false;
    unsigned long seconds = (pumpLastActiveTime - pumpStartTime) / 1000;
    Serial.println("Pump stopped after " + String(seconds) + " seconds.");
    if (seconds >= MIN_SHOT_SECONDS) {
      lastShotSeconds = seconds;
      shotCount++;
      saveStoredData();
      Serial.println("Shot count is " + String(shotCount));
    }
  }
}


/*
 * Hx temperature trend and machine status
 */
void recordHxTemp() {
  static unsigned long lastSampleTime = 0;
  if (!machineDataValid) {
    hxHistoryCount = 0;
    return;
  }
  if (hxHistoryCount > 0 && millis() - lastSampleTime < TREND_SAMPLE_INTERVAL) {
    return;
  }
  lastSampleTime = millis();
  hxHistory[hxHistoryNext] = machine.hxTemp;
  hxHistoryNext = (hxHistoryNext + 1) % TREND_SAMPLES;
  if (hxHistoryCount < TREND_SAMPLES) {
    hxHistoryCount++;
  }
}

// change of the hx temperature over the last 60 s, false until 60 s of data are available
bool getHxTrend(int &delta) {
  if (hxHistoryCount < TREND_SAMPLES) {
    return false;
  }
  // once the buffer is full, the next slot holds the oldest sample
  delta = machine.hxTemp - hxHistory[hxHistoryNext];
  return true;
}

// after switching on, the hx temperature overshoots to over 100 °C and then settles in the brew range,
// so the machine is only ready once the temperature is in range and no longer rising
MachineStatus getMachineStatus() {
  if (!machineDataValid) {
    return NO_DATA;
  }
  int delta;
  bool rising = !getHxTrend(delta) || delta >= TREND_THRESHOLD;
  if (machine.hxTemp < BREW_TEMP_MIN || rising) {
    return HEATING;
  }
  if (machine.hxTemp > BREW_TEMP_MAX) {
    return COOLING;
  }
  return READY;
}

// the warm-up starts when the machine sends data with the hx temperature below the brew range and ends once it is ready
void updateWarmup() {
  static bool wasDataValid = false;
  if (!machineDataValid) {
    wasDataValid = false;
    warmingUp = false;
    return;
  }
  if (!wasDataValid) {
    wasDataValid = true;
    if (machine.hxTemp < BREW_TEMP_MIN) {
      warmingUp = true;
      warmupFromCold = machine.hxTemp < WARMUP_COLD_TEMP;
      warmupStartTime = millis();
    }
  }
  if (warmingUp && getMachineStatus() == READY) {
    warmingUp = false;
    unsigned long seconds = (millis() - warmupStartTime) / 1000;
    Serial.println("Warm-up took " + String(seconds) + " seconds.");
    if (warmupFromCold) {
      warmupSeconds = seconds;
      saveStoredData();
    }
  }
}

const char *getStatusText(MachineStatus status) {
  switch (status) {
    case READY: return "READY";
    case HEATING: return "HEATING";
    case COOLING: return "COOLING";
    default: return "NO DATA";
  }
}

/*
 * Display
 */
void updateDisplay() {
  display.clearDisplay();
  if (pumpRunning) {
    drawBrewScreen();
  } else if (!warmingUp && millis() - pumpLastActiveTime > SCREENSAVER_TIMEOUT) {
    drawScreensaver();
  } else {
    drawIdleScreen();
  }
  display.display();
}

// big timer and a progress bar with the target zone while the pump runs
void drawBrewScreen() {
  unsigned long elapsed = millis() - pumpStartTime;
  display.setTextSize(6);
  display.setCursor(31, 0);
  display.printf("%02lu", min(elapsed / 1000, 99UL));

  const int16_t barX = 2, barWidth = 124;
  display.drawRect(0, 52, 128, 12, SSD1306_WHITE);
  display.fillRect(barX, 54, min(elapsed, PROGRESS_BAR_SECONDS * 1000) * barWidth / (PROGRESS_BAR_SECONDS * 1000), 8, SSD1306_WHITE);
  // target zone markers, inverted so they stay visible on the filled bar
  for (unsigned long seconds : {TARGET_SHOT_MIN, TARGET_SHOT_MAX}) {
    int16_t x = barX + seconds * barWidth / PROGRESS_BAR_SECONDS;
    display.drawFastVLine(x, 46, 5, SSD1306_WHITE);
    display.drawFastVLine(x, 53, 10, SSD1306_INVERSE);
  }
}

// status line on top, hx and steam temperature on the left, last shot time on the right
void drawIdleScreen() {
  MachineStatus status = getMachineStatus();
  drawStatusLine(status);
  if (warmingUp) {
    drawWarmupProgress();
  }

  // bottom-aligned with the steam temperature
  display.setTextSize(3);
  display.setCursor(92, 31);
  if (lastShotSeconds > 0) {
    display.printf("%02lu", min(lastShotSeconds, 99UL));
  } else {
    display.print("--");
  }
  display.setTextSize(1);
  display.setCursor(98, 55); // centered below the time
  display.print("LAST");

  if (status == NO_DATA) {
    return;
  }
  drawHxTemp(0, 22, 3);
  display.setTextSize(2);
  display.setCursor(18, 48); // digits end where the hx digits end
  display.printf("%3d%c", machine.steamTemp, (char)247);
}

// heater indicator, status and shot count
void drawStatusLine(MachineStatus status) {
  if (status != NO_DATA) {
    if (machine.heating) {
      display.fillCircle(3, 5, 3, SSD1306_WHITE);
    } else {
      display.drawCircle(3, 5, 3, SSD1306_WHITE);
    }
  }
  display.setTextSize(1);
  display.setCursor(10, 2);
  display.print(getStatusText(status));

  // right-aligned, a character needs its full 6 px or it wraps to the next line
  char count[12];
  int length = snprintf(count, sizeof(count), "#%lu", (unsigned long)shotCount);
  display.setCursor(display.width() - length * 6, 2);
  display.print(count);
}

// time left after the status and a progress bar below the status line, blinking once the expected time has passed
void drawWarmupProgress() {
  unsigned long elapsed = (millis() - warmupStartTime) / 1000;
  if (elapsed < warmupSeconds) {
    unsigned long left = warmupSeconds - elapsed;
    display.setTextSize(1);
    display.setCursor(58, 2);
    display.printf("%lu:%02lu", left / 60, left % 60);
  } else if (millis() / 500 % 2) {
    return;
  }
  display.drawRect(0, 13, 128, 5, SSD1306_WHITE);
  display.fillRect(1, 14, min(elapsed, warmupSeconds) * 126 / warmupSeconds, 3, SSD1306_WHITE);
}

// status and hx temperature bouncing around the screen to prevent burn-in
void drawScreensaver() {
  const int16_t width = 84, height = 36; // "HEATING" in size 2 is the widest content
  static int16_t x = 0, y = 0, dx = 1, dy = 1;
  static unsigned long lastStepTime = 0;
  if (millis() - lastStepTime >= SCREENSAVER_STEP_INTERVAL) {
    lastStepTime = millis();
    if (x + dx < 0 || x + dx > display.width() - width) dx = -dx;
    if (y + dy < 0 || y + dy > display.height() - height) dy = -dy;
    x += dx;
    y += dy;
  }

  MachineStatus status = getMachineStatus();
  display.setTextSize(2);
  display.setCursor(x, y);
  display.print(getStatusText(status));
  if (status != NO_DATA) {
    drawHxTemp(x, y + 20, 2);
  }
}

// hx temperature right-aligned to 3 digits
void drawHxTemp(int16_t x, int16_t y, uint8_t size) {
  display.setTextSize(size);
  display.setCursor(x, y);
  display.printf("%3d%c", machine.hxTemp, (char)247);
}
