// pins (NodeMCU labels in brackets)
const uint8_t PIN_MACHINE_RX = 14; // [D5] connected to TX of the machine
const uint8_t PIN_MACHINE_TX = 12; // [D6] connected to RX of the machine
const uint8_t PIN_PUMP = 13;       // [D7] reed switch, LOW while the pump runs
const uint8_t PIN_OLED_SDA = 4;    // [D2]
const uint8_t PIN_OLED_SCL = 0;    // [D3]

// settings
const unsigned long SCREENSAVER_TIMEOUT = 15UL * 60 * 1000; // ms without pump activity until the screensaver starts
const unsigned long SCREENSAVER_STEP_INTERVAL = 500;        // ms between screensaver movements
const unsigned long SCREENSAVER_WAKE_SECONDS = 10;          // shorter pump runs during the screensaver end it only briefly
const unsigned long SCREENSAVER_SHORT_TIMEOUT = 5UL * 60 * 1000; // ms until the screensaver returns after such a short run
const unsigned long DISPLAY_OFF_TIMEOUT = 10UL * 60 * 1000; // ms without machine data until the display switches off
const unsigned long DISPLAY_INTERVAL = 100;                 // ms between display refreshes
const unsigned long PUMP_STOP_DELAY = 500;                  // ms the reed switch has to be open before the pump counts as stopped
const unsigned long MACHINE_TIMEOUT = 5000;                 // ms without serial data until the output is requested again
const unsigned long MACHINE_OFF_TIMEOUT = 20000;            // ms without machine data until it counts as switched off
const unsigned long BREW_SCREEN_DELAY = 500;                // ms the pump has to run before the brew screen shows
const unsigned long MIN_SHOT_SECONDS = 20;                  // shorter pump runs are flushes, not shots
const unsigned long SHOT_HOLD_TIME = 5000;                  // ms the brew screen keeps showing the time after a shot
const unsigned long TARGET_SHOT_MIN = 25;                   // s, start of the target zone on the brew progress bar
const unsigned long TARGET_SHOT_MAX = 35;                   // s, end of the target zone
const unsigned long PROGRESS_BAR_SECONDS = 40;              // s, a full progress bar
const int DEFAULT_BREW_TEMP_MIN = 93;                       // °C, hx temperature range in which the machine is ready
const int DEFAULT_BREW_TEMP_MAX = 94;                       // °C, both can be changed on the web page
const int BREW_TEMP_LIMIT_MIN = 80;                         // °C, allowed values for the brew range on the web page
const int BREW_TEMP_LIMIT_MAX = 105;                        // °C
const unsigned long TREND_SAMPLE_INTERVAL = 5000;           // ms between hx temperature samples
const uint8_t TREND_SAMPLES = 13;                           // samples kept, 13 * 5 s covers the last 60 s
const int TREND_THRESHOLD = 2;                              // °C change over 60 s that counts as rising or falling
const unsigned long WARMUP_SECONDS = 30UL * 60;             // s, expected warm-up time until a cold start has been measured
const unsigned long WARMUP_SECONDS_MIN = 15UL * 60;         // s, measured warm-up times outside this range are not used
const unsigned long WARMUP_SECONDS_MAX = 45UL * 60;         // s
const int WARMUP_COLD_TEMP = 40;                            // °C, warm-ups starting below this hx temperature are measured
const uint8_t WARMUP_START_READINGS = 3;                    // readings after switching on whose median decides on a warm-up
const unsigned long WARMUP_RTC_INTERVAL = 5000;             // ms between saves of the warm-up progress to the RTC memory
const unsigned long HISTORY_INTERVAL = 10000;               // ms between temperature samples for the chart on the web page
const uint16_t HISTORY_SAMPLES = 360;                       // samples kept, 360 * 10 s covers the last hour
const uint8_t RECENT_SHOTS = 10;                            // shots kept for the chart on the web page
const int MACHINE_SERIAL_BUFFER = 128;                      // bytes, holds about 130 ms of machine data while a web request blocks
const uint32_t INITIAL_SHOT_COUNT = 5432;                   // used only if no shot count is stored on the ESP yet
const char *HOSTNAME = "marax-timer";                       // network name for OTA updates and the web page

#include <Adafruit_SSD1306.h> // install via Arduino Library Manager
#include <ArduinoOTA.h>
#include <EEPROM.h>
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <SoftwareSerial.h>
#include <Wire.h>
#include "secrets.h" // copy secrets.h.example to secrets.h and fill in your credentials
#include "web.h"
#include "warmup.h"  // end of the warm-up after switching on
#include "machine.h" // parser of the machine's serial output

MachineData machine;
bool machineDataValid = false;
uint32_t machineReadings = 0; // valid lines received, tells a new reading apart from the held one
unsigned long lastMachineDataTime = 0;
unsigned long lastValidDataTime = 0;

// pump and shot state
bool pumpRunning = false;
unsigned long pumpStartTime = 0;
unsigned long pumpLastActiveTime = 0;
unsigned long lastActivityTime = 0; // end of the last pump run that counts as activity for the screensaver
bool screensaverActive = false;
bool pumpStartedInScreensaver = false;
unsigned long screensaverTimeout = SCREENSAVER_TIMEOUT; // shorter after a short pump run woke the screensaver
unsigned long lastShotSeconds = 0;
bool shotEnded = false; // a shot has ended since the ESP started, the brew screen holds its time for SHOT_HOLD_TIME
unsigned long shotEndTime = 0;
uint32_t shotCount = 0;
uint32_t shotsSinceStart = 0; // since the ESP started, usually since switching on the machine

// hx temperature range in which the machine is ready
int brewTempMin = DEFAULT_BREW_TEMP_MIN;
int brewTempMax = DEFAULT_BREW_TEMP_MAX;

// warm-up after switching on, its expected duration is the measured duration of the last cold start
bool warmingUp = false;
bool warmupFromCold = false;
warmup::Tracker warmupTracker; // detects the end of the warm-up, see warmup.h
unsigned long warmupStartTime = 0;
unsigned long warmupSeconds = WARMUP_SECONDS;
bool warmupDecided = false; // whether it has been decided since switching on if the machine warms up

// warm-up state kept in the RTC memory across restarts of the ESP, see restoreWarmup()
struct RtcWarmup {
  uint32_t magic;
  uint32_t warmingUp;
  uint32_t fromCold;
  uint32_t peaked;
  uint32_t elapsed; // ms since the warm-up started
  uint32_t checksum;
};
const uint32_t RTC_MAGIC = 0x4D525857; // "MRXW"
const uint32_t RTC_OFFSET = 64;        // in 4-byte blocks, OTA uses the first 32 blocks of the RTC user memory

// hx temperature history for the trend, a ring buffer
int hxHistory[TREND_SAMPLES];
uint8_t hxHistoryCount = 0;
uint8_t hxHistoryNext = 0;

// temperature history and recent shots for the web page, ring buffers, 0 marks samples without machine data
uint8_t hxSamples[HISTORY_SAMPLES];
uint8_t steamSamples[HISTORY_SAMPLES];
uint16_t samplesCount = 0;
uint16_t samplesNext = 0;
struct Shot {
  unsigned long endTime;
  unsigned long seconds;
};
Shot recentShots[RECENT_SHOTS];
uint8_t recentShotsCount = 0;
uint8_t recentShotsNext = 0;

enum MachineStatus { NO_DATA, HEATING, COOLING, READY };

unsigned long lastDisplayUpdateTime = 0;

// data persisted in the ESP's flash (EEPROM emulation)
struct StoredData {
  uint32_t magic;
  uint32_t shotCount;
  uint32_t lastShotSeconds; // added in version 2
  uint32_t warmupSeconds;   // added in version 2
  int32_t brewTempMin;      // added in version 3
  int32_t brewTempMax;      // added in version 3
};
const uint32_t STORED_MAGIC_V1 = 0x4D415258; // "MARX", version 1 only stored the shot count
const uint32_t STORED_MAGIC_V2 = 0x4D525832; // "MRX2", version 2 added the last shot and warm-up time
const uint32_t STORED_MAGIC = 0x4D525833;    // "MRX3", marks the stored data as initialized

Adafruit_SSD1306 display(128, 64, &Wire, -1);
SoftwareSerial machineSerial(PIN_MACHINE_RX, PIN_MACHINE_TX);
ESP8266WebServer server(80);

void setup() {
  Serial.begin(9600);        // USB serial for debugging
  // serial output of the MaraX, the buffer also takes about 10 * 4 bytes of RAM per byte for the raw signal
  machineSerial.begin(9600, SWSERIAL_8N1, PIN_MACHINE_RX, PIN_MACHINE_TX, false, MACHINE_SERIAL_BUFFER);

  pinMode(PIN_PUMP, INPUT_PULLUP);

  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("Display not found.");
  }
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.display();

  loadStoredData();
  restoreWarmup();
  setupNetwork();

  // 0x11 is XON, which asks the machine to (re)start sending its status
  machineSerial.write(0x11);
}

void loop() {
  handleNetwork();
  readMachineSerial();
  updatePump();
  recordHxTemp();
  recordHistory();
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
    brewTempMin = stored.brewTempMin;
    brewTempMax = stored.brewTempMax;
  } else {
    // keep what older versions stored, everything else starts with the defaults
    bool v1 = stored.magic == STORED_MAGIC_V1, v2 = stored.magic == STORED_MAGIC_V2;
    shotCount = v1 || v2 ? stored.shotCount : INITIAL_SHOT_COUNT;
    if (v2) {
      lastShotSeconds = stored.lastShotSeconds;
      warmupSeconds = stored.warmupSeconds;
    }
    saveStoredData();
  }
  // a stored warm-up time outside the plausible range would distort the countdown, start from the default instead
  if (warmupSeconds < WARMUP_SECONDS_MIN || warmupSeconds > WARMUP_SECONDS_MAX) {
    warmupSeconds = WARMUP_SECONDS;
  }
  Serial.println("Shot count is " + String(shotCount));
}

void saveStoredData() {
  StoredData stored = {STORED_MAGIC, shotCount, lastShotSeconds, warmupSeconds, brewTempMin, brewTempMax};
  EEPROM.put(0, stored);
  if (!EEPROM.commit()) {
    Serial.println("Saving data failed.");
  }
}

/*
 * OTA updates and web page. WiFi connects in the background, so the timer also works without it.
 */
void setupNetwork() {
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

  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html", WEB_PAGE); });
  server.on("/api/status", HTTP_GET, handleStatusRequest);
  server.on("/api/history", HTTP_GET, handleHistoryRequest);
  server.on("/api/shot-count", HTTP_POST, handleShotCountRequest);
  server.on("/api/brew-range", HTTP_POST, handleBrewRangeRequest);
}

void handleNetwork() {
  static bool started = false;
  if (WiFi.status() != WL_CONNECTED) {
    return;
  }
  if (!started) {
    ArduinoOTA.begin(); // also starts mDNS for HOSTNAME.local
    server.begin();
    MDNS.addService("http", "tcp", 80);
    started = true;
    Serial.println("WiFi connected, OTA ready at " + WiFi.localIP().toString());
  }
  ArduinoOTA.handle();
  server.handleClient();
}

void handleStatusRequest() {
  MachineStatus status = getMachineStatus();
  char json[512];
  snprintf(json, sizeof(json),
           "{\"status\":\"%s\",\"hxTemp\":%d,\"steamTemp\":%d,\"targetSteamTemp\":%d,\"heating\":%s,\"mode\":\"%c\","
           "\"pumpRunning\":%s,\"brewMillis\":%lu,\"lastShotSeconds\":%lu,\"shotCount\":%lu,\"shotsSinceStart\":%lu,"
           "\"warmingUp\":%s,\"warmupElapsed\":%lu,\"warmupSeconds\":%lu,\"uptime\":%lu,"
           "\"brewTempMin\":%d,\"brewTempMax\":%d,\"targetShotMin\":%lu,\"targetShotMax\":%lu,\"progressBarSeconds\":%lu}",
           getStatusText(status), machine.hxTemp, machine.steamTemp, machine.targetSteamTemp,
           machine.heating ? "true" : "false", status == NO_DATA ? '-' : machine.mode,
           pumpRunning ? "true" : "false", pumpRunning ? millis() - pumpStartTime : 0, lastShotSeconds,
           (unsigned long)shotCount, (unsigned long)shotsSinceStart, warmingUp ? "true" : "false",
           warmingUp ? (millis() - warmupStartTime) / 1000 : 0, warmupSeconds, millis() / 1000,
           brewTempMin, brewTempMax, TARGET_SHOT_MIN, TARGET_SHOT_MAX, PROGRESS_BAR_SECONDS);
  server.send(200, "application/json", json);
}

// temperatures oldest first and shots by their age in seconds
void handleHistoryRequest() {
  String json;
  json.reserve(4 * 2 * HISTORY_SAMPLES + 512);
  json += "{\"interval\":" + String(HISTORY_INTERVAL / 1000) + ",\"samples\":" + String(HISTORY_SAMPLES);
  for (uint8_t *samples : {hxSamples, steamSamples}) {
    json += samples == hxSamples ? ",\"hx\":[" : ",\"steam\":[";
    for (uint16_t i = 0; i < samplesCount; i++) {
      // once the buffer is full, the next slot holds the oldest sample
      uint16_t index = (samplesNext + HISTORY_SAMPLES - samplesCount + i) % HISTORY_SAMPLES;
      json += (i ? "," : "") + String(samples[index]);
    }
    json += "]";
  }
  json += ",\"shots\":[";
  for (uint8_t i = 0; i < recentShotsCount; i++) {
    const Shot &shot = recentShots[(recentShotsNext + RECENT_SHOTS - recentShotsCount + i) % RECENT_SHOTS];
    json += (i ? ",{\"age\":" : "{\"age\":") + String((millis() - shot.endTime) / 1000) + ",\"seconds\":" + String(shot.seconds) + "}";
  }
  json += "]}";
  server.send(200, "application/json", json);
}

// settings are protected by the OTA password
bool checkPassword() {
  if (server.arg("password") != OTA_PASSWORD) {
    server.send(403, "text/plain", "Wrong password.");
    return false;
  }
  return true;
}

// a whole number from min to max, false if the argument is anything else
bool parseNumberArg(const char *name, long min, long max, long &value) {
  String text = server.arg(name);
  value = text.toInt();
  return text.length() > 0 && text.length() <= 9 && String(value) == text && value >= min && value <= max;
}

void handleShotCountRequest() {
  if (!checkPassword()) {
    return;
  }
  long count;
  if (!parseNumberArg("count", 0, 999999999, count)) {
    server.send(400, "text/plain", "Invalid shot count.");
    return;
  }
  shotCount = count;
  saveStoredData();
  Serial.println("Shot count set to " + String(shotCount));
  server.send(200, "text/plain", "Shot count set to " + String(shotCount) + ".");
}

void handleBrewRangeRequest() {
  if (!checkPassword()) {
    return;
  }
  long low, high;
  if (!parseNumberArg("min", BREW_TEMP_LIMIT_MIN, BREW_TEMP_LIMIT_MAX, low) ||
      !parseNumberArg("max", BREW_TEMP_LIMIT_MIN, BREW_TEMP_LIMIT_MAX, high) || low > high) {
    server.send(400, "text/plain; charset=utf-8", "Invalid range, use " + String(BREW_TEMP_LIMIT_MIN) + " to " +
                                                      String(BREW_TEMP_LIMIT_MAX) + " °C with the minimum not above the maximum.");
    return;
  }
  brewTempMin = low;
  brewTempMax = high;
  saveStoredData();
  Serial.println("Brew range set to " + String(brewTempMin) + "-" + String(brewTempMax) + " °C");
  server.send(200, "text/plain; charset=utf-8", "Brew range set to " + String(brewTempMin) + "–" + String(brewTempMax) + " °C.");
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
        machineReadings++;
        lastValidDataTime = millis();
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
      pumpStartedInScreensaver = screensaverActive;
      Serial.println("Pump started.");
    }
  } else if (pumpRunning && now - pumpLastActiveTime > PUMP_STOP_DELAY) {
    pumpRunning = false;
    unsigned long seconds = (pumpLastActiveTime - pumpStartTime) / 1000;
    Serial.println("Pump stopped after " + String(seconds) + " seconds.");
    // short runs during the screensaver are either the boiler refill or a flush before a shot, they can't be told
    // apart, so they wake the display but the screensaver returns sooner, only longer runs restore the full timeout
    if (seconds >= SCREENSAVER_WAKE_SECONDS) {
      screensaverTimeout = SCREENSAVER_TIMEOUT;
    } else if (pumpStartedInScreensaver) {
      screensaverTimeout = SCREENSAVER_SHORT_TIMEOUT;
    }
    lastActivityTime = pumpLastActiveTime;
    if (seconds >= MIN_SHOT_SECONDS) {
      lastShotSeconds = seconds;
      shotEnded = true;
      shotEndTime = now;
      shotCount++;
      shotsSinceStart++;
      saveStoredData();
      recentShots[recentShotsNext] = {pumpLastActiveTime, seconds};
      recentShotsNext = (recentShotsNext + 1) % RECENT_SHOTS;
      if (recentShotsCount < RECENT_SHOTS) {
        recentShotsCount++;
      }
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

void recordHistory() {
  static unsigned long lastSampleTime = 0;
  if (samplesCount > 0 && millis() - lastSampleTime < HISTORY_INTERVAL) {
    return;
  }
  lastSampleTime = millis();
  hxSamples[samplesNext] = machineDataValid ? constrain(machine.hxTemp, 1, 255) : 0;
  steamSamples[samplesNext] = machineDataValid ? constrain(machine.steamTemp, 1, 255) : 0;
  samplesNext = (samplesNext + 1) % HISTORY_SAMPLES;
  if (samplesCount < HISTORY_SAMPLES) {
    samplesCount++;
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
  if (warmingUp) {
    return warmupTracker.peaked ? COOLING : HEATING;
  }
  int delta;
  bool rising = !getHxTrend(delta) || delta >= TREND_THRESHOLD;
  if (machine.hxTemp < brewTempMin || rising) {
    return HEATING;
  }
  if (machine.hxTemp > brewTempMax) {
    return COOLING;
  }
  return READY;
}

// the warm-up starts when the machine switches on with the hx temperature below the brew range and ends once the
// temperature has settled in the band from the bottom of the brew range to one degree above its top, see warmup.h;
// the start is decided on the median of the first readings, so a single garbled line can't start or skip it
void updateWarmup() {
  static uint32_t lastReading = 0;
  static int startTemps[WARMUP_START_READINGS];
  static uint8_t startCount = 0;
  static unsigned long lastRtcSaveTime = 0;
  if (!machineDataValid) {
    // short gaps in the serial data don't count as switching off
    if ((warmupDecided || startCount > 0) && millis() - lastValidDataTime > MACHINE_OFF_TIMEOUT) {
      warmupDecided = false;
      startCount = 0;
      warmingUp = false;
      clearRtcWarmup();
    }
    return;
  }
  if (machineReadings == lastReading) {
    return;
  }
  lastReading = machineReadings;

  if (!warmupDecided) {
    startTemps[startCount++] = machine.hxTemp;
    if (startCount < WARMUP_START_READINGS) {
      return;
    }
    startCount = 0;
    warmupDecided = true;
    int hx = medianOf3(startTemps[0], startTemps[1], startTemps[2]);
    if (hx < brewTempMin) {
      warmingUp = true;
      warmupFromCold = hx < WARMUP_COLD_TEMP;
      warmupTracker.reset();
      warmupStartTime = millis();
      Serial.println("Warm-up started at " + String(hx) + " °C.");
    }
    saveRtcWarmup();
    lastRtcSaveTime = millis();
  }
  if (!warmingUp) {
    return;
  }

  if (warmupTracker.update(machine.hxTemp, brewTempMin, brewTempMax + 1, millis())) {
    warmingUp = false;
    saveRtcWarmup();
    unsigned long seconds = (millis() - warmupStartTime) / 1000;
    Serial.println("Warm-up took " + String(seconds) + " seconds.");
    // only a cold start that overshot as usual measures the warm-up time; a shot during the warm-up or a
    // restart of the ESP would otherwise store a wrong time (2026-11-30 stored 3643 s instead of ~1900 s)
    if (warmupFromCold && warmupTracker.peaked && seconds >= WARMUP_SECONDS_MIN && seconds <= WARMUP_SECONDS_MAX) {
      warmupSeconds = seconds;
      saveStoredData();
    }
  } else if (millis() - lastRtcSaveTime >= WARMUP_RTC_INTERVAL) {
    saveRtcWarmup();
    lastRtcSaveTime = millis();
  }
}

/*
 * Warm-up state in the RTC memory
 *
 * The RTC memory survives a restart of the ESP (OTA update, crash, watchdog) but not a power cut. The ESP gets its
 * power from the machine, so valid data there means the machine was already on: a restart then resumes a running
 * warm-up, and doesn't start one on a machine that was already warm, e.g. below the brew range right after a shot.
 * Without valid data the machine was just switched on and the first readings decide.
 */
uint32_t rtcChecksum(const RtcWarmup &rtc) {
  const uint32_t *words = (const uint32_t *)&rtc;
  uint32_t checksum = 0x5A17C0DE;
  for (size_t i = 0; i < offsetof(RtcWarmup, checksum) / sizeof(uint32_t); i++) {
    checksum = ((checksum << 5) | (checksum >> 27)) ^ words[i];
  }
  return checksum;
}

void saveRtcWarmup() {
  RtcWarmup rtc = {RTC_MAGIC, warmingUp, warmupFromCold, warmupTracker.peaked,
                   warmingUp ? millis() - warmupStartTime : 0, 0};
  rtc.checksum = rtcChecksum(rtc);
  ESP.rtcUserMemoryWrite(RTC_OFFSET, (uint32_t *)&rtc, sizeof(rtc));
}

void clearRtcWarmup() {
  RtcWarmup rtc = {};
  ESP.rtcUserMemoryWrite(RTC_OFFSET, (uint32_t *)&rtc, sizeof(rtc));
}

void restoreWarmup() {
  RtcWarmup rtc;
  if (!ESP.rtcUserMemoryRead(RTC_OFFSET, (uint32_t *)&rtc, sizeof(rtc)) || rtc.magic != RTC_MAGIC ||
      rtc.checksum != rtcChecksum(rtc)) {
    Serial.println("Switched on, the first readings decide on a warm-up.");
    return;
  }
  warmupDecided = true;
  if (rtc.warmingUp) {
    // the elapsed time and the peak are kept, the settle time in the band starts again
    warmingUp = true;
    warmupFromCold = rtc.fromCold;
    warmupTracker.reset();
    warmupTracker.peaked = rtc.peaked;
    warmupStartTime = millis() - rtc.elapsed;
    Serial.println("Restarted during the warm-up, resuming it.");
  } else {
    Serial.println("Restarted with the machine on, no warm-up.");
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
  // short pump runs like the boiler refill don't switch to the brew screen
  bool brewing = pumpRunning && millis() - pumpStartTime >= BREW_SCREEN_DELAY;
  bool holdingShot = !pumpRunning && shotEnded && millis() - shotEndTime < SHOT_HOLD_TIME;
  bool screensaver = !brewing && !holdingShot && !warmingUp && millis() - lastActivityTime > screensaverTimeout;
  screensaverActive = screensaver;
  bool off = !pumpRunning && millis() - lastValidDataTime > DISPLAY_OFF_TIMEOUT;
  bool outOfRange = machineDataValid && (machine.hxTemp < brewTempMin || machine.hxTemp > brewTempMax);
  setDisplayPower(off, screensaver);
  if (off) {
    return;
  }

  display.clearDisplay();
  if (brewing) {
    drawBrewScreen(true);
  } else if (holdingShot) {
    drawBrewScreen((millis() - shotEndTime) / 300 % 2 == 0); // the frozen time blinks
  } else if (warmingUp) {
    drawWarmupScreen();
  } else if (screensaver) {
    drawScreensaver();
  } else if (outOfRange) {
    drawOutOfRangeScreen();
  } else {
    drawIdleScreen();
  }
  display.display();
}

// the screensaver is dimmed to reduce burn-in
void setDisplayPower(bool off, bool dimmed) {
  static bool isOff = false, isDimmed = false;
  if (off != isOff) {
    display.ssd1306_command(off ? SSD1306_DISPLAYOFF : SSD1306_DISPLAYON);
    isOff = off;
  }
  if (dimmed != isDimmed) {
    display.dim(dimmed);
    isDimmed = dimmed;
  }
}

// big timer and a progress bar with the target zone while the pump runs and frozen for a while after a shot,
// the time stops counting once the reed switch opens so it matches the stored shot time
void drawBrewScreen(bool showTime) {
  unsigned long elapsed = pumpLastActiveTime - pumpStartTime;
  if (showTime) {
    display.setTextSize(6);
    display.setCursor(31, 0);
    display.printf("%02lu", min(elapsed / 1000, 99UL));
  }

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
  display.setCursor(0, 48);
  display.printf("%d%c", machine.steamTemp, (char)247);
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

// hx temperature and a progress bar like on the brew screen, the full bar blinks once the expected time has passed
void drawWarmupScreen() {
  printCentered("HEATING", 2, 3);
  if (machineDataValid) {
    char text[8];
    snprintf(text, sizeof(text), "%d%c", machine.hxTemp, (char)247);
    printCentered(text, 3, 23);
  }

  unsigned long elapsed = (millis() - warmupStartTime) / 1000;
  display.drawRect(0, 52, 128, 12, SSD1306_WHITE);
  if (elapsed < warmupSeconds || millis() / 500 % 2) {
    display.fillRect(2, 54, min(elapsed, warmupSeconds) * 124 / warmupSeconds, 8, SSD1306_WHITE);
  }
}

// hx temperature outside the brew range after the warm-up, e.g. after a shot or after steaming
void drawOutOfRangeScreen() {
  printCentered(machine.hxTemp > brewTempMax ? "SETTLING" : "HEATING", 2, 7);
  char text[8];
  snprintf(text, sizeof(text), "%d%c", machine.hxTemp, (char)247);
  printCentered(text, 4, 29);
}

void printCentered(const char *text, uint8_t size, int16_t y) {
  display.setTextSize(size);
  display.setCursor((display.width() - ((int)strlen(text) * 6 - 1) * size) / 2, y); // the last column of a character is spacing
  display.print(text);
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

void drawHxTemp(int16_t x, int16_t y, uint8_t size) {
  display.setTextSize(size);
  display.setCursor(x, y);
  display.printf("%d%c", machine.hxTemp, (char)247);
}
