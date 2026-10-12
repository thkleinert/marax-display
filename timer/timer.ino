// pins (NodeMCU labels in brackets)
const uint8_t PIN_MACHINE_RX = 14; // [D5] connected to TX of the machine
const uint8_t PIN_MACHINE_TX = 12; // [D6] connected to RX of the machine
const uint8_t PIN_PUMP = 13;       // [D7] reed switch, LOW while the pump runs
const uint8_t PIN_OLED_SDA = 4;    // [D2]
const uint8_t PIN_OLED_SCL = 0;    // [D3]

// settings
const unsigned long DISPLAY_TIMEOUT = 20UL * 60 * 1000;  // ms without pump activity until the display turns off
const unsigned long DISPLAY_INTERVAL = 100;              // ms between display refreshes
const unsigned long PUMP_STOP_DELAY = 500;               // ms the reed switch has to be open before the pump counts as stopped
const unsigned long MACHINE_TIMEOUT = 5000;              // ms without serial data until the output is requested again
const unsigned long MIN_SHOT_SECONDS = 20;               // shorter pump runs are flushes, not shots
const uint32_t INITIAL_SHOT_COUNT = 5432;                // used only if no shot count is stored on the ESP yet
const char *HOSTNAME = "marax-timer";                    // network name for OTA updates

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

// display state
bool displayOn = true;
unsigned long lastDisplayUpdateTime = 0;

// shot count persisted in the ESP's flash (EEPROM emulation)
struct StoredShotCount {
  uint32_t magic;
  uint32_t count;
};
const uint32_t SHOT_COUNT_MAGIC = 0x4D415258; // "MARX", marks the stored value as initialized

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

  loadShotCount();
  setupOta();

  // 0x11 is XON, which asks the machine to (re)start sending its status
  machineSerial.write(0x11);
}

void loop() {
  handleOta();
  readMachineSerial();
  updatePump();
  updateDisplayTimeout();

  if (millis() - lastDisplayUpdateTime >= DISPLAY_INTERVAL) {
    lastDisplayUpdateTime = millis();
    updateDisplay();
  }
}

/*
 * Shot count storage
 */
void loadShotCount() {
  EEPROM.begin(sizeof(StoredShotCount));
  StoredShotCount stored;
  EEPROM.get(0, stored);
  if (stored.magic == SHOT_COUNT_MAGIC) {
    shotCount = stored.count;
  } else {
    shotCount = INITIAL_SHOT_COUNT;
    saveShotCount();
  }
  Serial.println("Shot count is " + String(shotCount));
}

void saveShotCount() {
  StoredShotCount stored = {SHOT_COUNT_MAGIC, shotCount};
  EEPROM.put(0, stored);
  if (!EEPROM.commit()) {
    Serial.println("Saving shot count failed.");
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
    setDisplayOn(true);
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
      setDisplayOn(true);
      Serial.println("Pump started.");
    }
  } else if (pumpRunning && now - pumpLastActiveTime > PUMP_STOP_DELAY) {
    pumpRunning = false;
    unsigned long seconds = (pumpLastActiveTime - pumpStartTime) / 1000;
    Serial.println("Pump stopped after " + String(seconds) + " seconds.");
    if (seconds >= MIN_SHOT_SECONDS) {
      lastShotSeconds = seconds;
      shotCount++;
      saveShotCount();
      Serial.println("Shot count is " + String(shotCount));
    }
  }
}

/*
 * Display
 */
void setDisplayOn(bool on) {
  if (on == displayOn) {
    return;
  }
  displayOn = on;
  display.ssd1306_command(on ? SSD1306_DISPLAYON : SSD1306_DISPLAYOFF);
  Serial.println(on ? "Switch on display." : "Switch off display.");
}

void updateDisplayTimeout() {
  if (displayOn && !pumpRunning && millis() - pumpLastActiveTime > DISPLAY_TIMEOUT) {
    setDisplayOn(false);
  }
}

void updateDisplay() {
  if (!displayOn) {
    return;
  }
  display.clearDisplay();
  if (pumpRunning) {
    drawRunningScreen();
  } else {
    drawIdleScreen();
  }
  display.display();
}

// big timer while the pump runs
void drawRunningScreen() {
  unsigned long seconds = (millis() - pumpStartTime) / 1000;
  display.setTextSize(7);
  display.setCursor(25, 8);
  display.printf("%02lu", min(seconds, 99UL));
}

// machine status on the left, last shot time and shot count on the right
void drawIdleScreen() {
  display.drawLine(74, 0, 74, 63, SSD1306_WHITE);

  // last shot time
  display.setTextSize(4);
  display.setCursor(80, 20);
  display.printf("%02lu", min(lastShotSeconds, 99UL));

  // shot count
  display.setTextSize(1);
  display.setCursor(78, 56);
  display.printf(" # %lu", (unsigned long)shotCount);

  if (!machineDataValid) {
    display.setCursor(1, 28);
    display.print("no data");
    return;
  }

  // mode: C = coffee, S = steam
  display.setTextSize(2);
  display.setCursor(1, 1);
  display.print(machine.mode == 'C' ? 'C' : machine.mode == 'V' ? 'S' : 'X');

  // filled circle while heating, empty circle otherwise
  if (machine.heating) {
    display.fillCircle(45, 7, 6, SSD1306_WHITE);
  } else {
    display.drawCircle(45, 7, 6, SSD1306_WHITE);
  }

  // hx temperature, "C" only fits for two-digit values
  display.setTextSize(3);
  display.setCursor(1, 20);
  display.printf("%02d%c", machine.hxTemp, (char)247);
  if (machine.hxTemp < 100) {
    display.print('C');
  }

  // steam temperature
  display.setTextSize(2);
  display.setCursor(1, 48);
  display.printf("%02d%cC", machine.steamTemp, (char)247);
}
