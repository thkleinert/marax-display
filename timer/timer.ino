// define pins
#define RX (14) // RX serial output of the machine
#define TX (12) // 12 TX serial output of the machine
#define PUMP_PIN (13) // reed switch
#define SDA (4) // SDA of the display
#define SCL (0) // SCL of the display
// #define TRIG (2) // trig pin of the ultrasonic sensor
// #define ECHO (5) // echo pin of the ultrasonic sensor

// include headers
#include <Adafruit_SSD1306.h> // install via Arduino Library Manager
#include <Adafruit_GFX.h> // install via Arduino Library Manager
#include <ESP8266WiFi.h>
#include <Timer.h> // https://github.com/JChristensen/Timer
#include <Wire.h>
#include <SoftwareSerial.h> // to allow serial communication on other digital pins
#include <InfluxDbClient.h>  // https://github.com/tobiasschuerg/InfluxDB-Client-for-Arduino#basic-code-for-influxdb-1

// set some globals
/// displays
bool influxConnected = false;
bool displayOn = true;
int timerCount = 0;
int prevTimerCount = 0;
bool pumpRunning = false;
int displayAutoOffTime = 20; // minutes
// timing
long pumpStartedTime = 0;
long pumpPausedTime = 0;
long pumpStoppedTime = 0;
long machineSerialLastUpdateTime = 0;
long writeToInfluxInterval = 1500; // ms
long lastWriteToInfluxTime = 0;
// chars for the serial output
const byte numChars = 32;
char receivedChars[numChars];
static byte ndx = 0;
char rc;
// shot count
long shotCount = 697;
// water level
// long ultrasonicTime = 1;
// float ultrasonicDistance = 0;
// float tank_height = 24.00; // cm
// float sound_velocity = 0.034;
// float fill_level = 0.00;

// credentials for WiFi and Influx
const char* ssid = "***REMOVED***";
const char* password = "***REMOVED***";
const char* influxdb_url = "***REMOVED***";
const char* influxdb_name = "home";
const char* influxdb_user = "***REMOVED***";
const char* influxdb_pw = "***REMOVED***";

// init display, serial, and timer
Adafruit_SSD1306 display(128, 64, &Wire, -1); // display
SoftwareSerial machineSerial(RX, TX); // machine serial output
Timer t; // timer
// init influx and add a global data point
InfluxDBClient influx_client(influxdb_url, influxdb_name);
Point sensor("sensor");

void setup() {

  // set speeds of serial communication
  Serial.begin(9600); // built-in serial communication that also goes to the USB
  machineSerial.begin(9600); // software serial to communicate with the machine (MaraX)

  // set pin modes
  pinMode(PUMP_PIN, INPUT_PULLUP); // set the pump_pin
  // pinMode(LED_BUILTIN, OUTPUT); // not sure what this is doing
  // digitalWrite(LED_BUILTIN, HIGH); // not sure what this is doing
  // pinMode(TRIG, OUTPUT); // sets the trigger pin as an Output
  // pinMode(ECHO, INPUT); // sets the echo pin as an Input

  // set pins of the display
  Wire.pins(SDA, SCL);

  // setup the display
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  display.clearDisplay();
  display.setTextColor(WHITE);
  display.display();

  // connect to Wifi
  Serial.println(String("Connect to: ") + String(ssid));
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected.");

  // setup influxdb
  influxConnected = influx_client.validateConnection();
  influx_client.setConnectionParamsV1(influxdb_url, influxdb_name, influxdb_user, influxdb_pw);
  influx_client.setWriteOptions(WriteOptions().batchSize(5));
  if (influxConnected) {
    Serial.println("Logged into influxdb.");
  } else {
    Serial.println("Influxdb login failed.");
  }

  // read last shot count
  String query = "from(bucket:\"home\") |> range(start: -168) |> filter(fn:(r) => r._measurement == \"sensor\" and r._field == \"shotCount\") |> last()";
  FluxQueryResult result = influx_client.query(query);
  // Check if there was an error
  if(result.getError() != "") {
    Serial.print("Query result error: ");
    Serial.println(result.getError());
  }
  while (result.next()) {
    // Get converted value for flux result column '_value' where there is RSSI value
    shotCount = result.getValueByName("_value").getLong();
  }

  // update the display and InflxuDB as timed events
  t.every(100, updateDisplayAndInflux);

  // fill the receivedChars array with 0's
  memset(receivedChars, 0, numChars);

  // I guess this .write(0x11) requests the machine to output
  machineSerial.write(0x11);
}

void loop() {
  t.update();
  detectChanges();
  getMachineOutput();
  // getWaterLevel();
}

/*
 * Get the serial output of the machine
 */
void getMachineOutput() {
  // entirely unsure how long this while loop runs...
  while (machineSerial.available() ) {
    machineSerialLastUpdateTime = millis(); // get latest update time

    // read a single char
    rc = machineSerial.read();

    // this reads until the end marker '\n' is found for the first time
    // then, it stores the char 'rc' correctly
    // not sure, if this is the most efficient way to handle this...
    if (rc != '\n') {
      receivedChars[ndx] = rc;
      ndx++;
      if (ndx >= numChars) {
        ndx = numChars - 1;
      }
    } else {
      receivedChars[ndx] = '\0';
      ndx = 0;
    }
  }

  // if last update is too long ago, then reset the receivedChars and request the machine to output
  if (millis() - machineSerialLastUpdateTime > 5000) {
    machineSerialLastUpdateTime = millis();
    memset(receivedChars, 0, numChars );
    Serial.println("Request serial output of the machine.");
    machineSerial.write(0x11);
  }
}

/*
 *  Detect any changes in the state of the machine
 */
void detectChanges() {
  digitalWrite(LED_BUILTIN, digitalRead(PUMP_PIN));

  // pump not running but pin indicates that it is running
  if (!pumpRunning && !digitalRead(PUMP_PIN)) {
    pumpStartedTime = millis();
    pumpRunning = true;
    displayOn = true; // also wake up the display
    Serial.println("Pump started.");
  }

  // pump running but pin indicates that it is not running
  if (pumpRunning && digitalRead(PUMP_PIN)) {
    // set pumpPausedTime
    if (pumpPausedTime == 0) {
      pumpPausedTime = millis();
    }
    // if it paused for 0.5s, then it really stopped
    if (millis() - pumpPausedTime > 500) {
      pumpRunning = false;
      pumpPausedTime = 0;
      pumpStoppedTime = millis();
      display.invertDisplay(false); // not sure if (or why) this is needed
      Serial.println("Pump stopped.");
      Serial.println("Pump ran for " +  String(prevTimerCount) + " seconds");
      if (timerCount >= 20) {
        shotCount += 1;
        Serial.println("Shot count is " + String(shotCount));
      }
    }
  } else {
    // keep this time at zero such that it does not interfere with the check if the pump is really off
    pumpPausedTime = 0;
  }

  // if pump is off long enough switch display off
  if (!pumpRunning && displayOn && pumpStoppedTime >= 0 && (millis() - pumpStoppedTime > 1000 * 60 * displayAutoOffTime)) {
    pumpStoppedTime = 0; // not sure if this is required
    displayOn = false;
    Serial.println("Switch off display.");
  }
}

/*
 * Get the timer.
 */
String getTimer() {
  char outMin[2];
  // get the correct count
  if (pumpRunning) {
    timerCount = (millis() - pumpStartedTime) / 1000;
    // if the timer runs long enough, store the timer
    if (timerCount > 20) {
      prevTimerCount = timerCount;
    }
  } else {
    timerCount = prevTimerCount;
  }
  if (timerCount > 99) {
    return "99";
  }
  // format and 'print' it into the char array
  // 0 left-pads the number with zeros instead of spaces
  // 2 is the width
  // u = unsigned decimal integer
  sprintf( outMin, "%02u", timerCount);
  return outMin;
}

/*
 * Get the water level.
 */
//void getWaterLevel() {
//  // Clear the pin
//  digitalWrite(TRIG, LOW);
//  delayMicroseconds(2);
//  digitalWrite(TRIG, HIGH);
//  delayMicroseconds(10);
//  digitalWrite(TRIG, LOW);
//
//  ultrasonicTime = pulseIn(ECHO, HIGH);
//  ultrasonicDistance = (ultrasonicTime / 2) * sound_velocity;
//  float new_fill_level = (1 - (ultrasonicDistance / tank_height)) * 100;
//  if (abs(new_fill_level - fill_level) > 0.9) {
//    fill_level = new_fill_level;
//  }
//}

void updateDisplayAndInflux() {

  // check if chars are valid
  bool charsValid = isdigit(receivedChars[23]) && isdigit(receivedChars[6]) && isdigit(receivedChars[7]) && isdigit(receivedChars[8]) && isdigit(receivedChars[14]) && isdigit(receivedChars[15]) && isdigit(receivedChars[16]);
  if (!charsValid) {
    Serial.println("Machine serial output invalid: " + String(receivedChars));
  }
  // update the display if the bool indicates that it should be on
  if (displayOn) {
    updateDisplay(charsValid);
  } else {
    // clear display
    display.clearDisplay();
    display.display();
  }

  // update influx if it is connected and only if pump is not running after some time interval
  if ((WiFi.status() == WL_CONNECTED) && (influxConnected) && (!pumpRunning) && (millis() - lastWriteToInfluxTime > writeToInfluxInterval) && (charsValid)) {
    updateInflux();
    lastWriteToInfluxTime = millis();
  }
}

void updateDisplay(bool charsValid) {
  // if pump is running, update the timer
  display.clearDisplay(); // clear the buffer, no immediate effect
  if (pumpRunning) {
    display.setTextSize(7);
    display.setCursor(25, 8);
    display.print(getTimer());
    display.display(); // make changes effective
  // else update the general display, if the received chars are valid
  } else if (charsValid) {
    // draw line
    display.drawLine(74, 0, 74, 63, SSD1306_WHITE);
    // draw time seconds
    display.setTextSize(4);
    display.setCursor(display.width() / 2 - 1 + 17, 20);
    display.print(getTimer());
    // draw machine state C/S
    if (receivedChars[0] ) {
      display.setTextSize(2);
      display.setCursor(1, 1);
      if (String(receivedChars[0]) == "C") {
        display.print("C");
      } else if (String(receivedChars[0]) == "V") {
        display.print("S");
      } else {
        display.print("X");
      }
    }

    // draw circle (filled circle) if heating is off (on)
    if (String(receivedChars[23]) == "1") {
      display.fillCircle(45, 7, 6, SSD1306_WHITE);
    } else if (String(receivedChars[23]) == "0") {
      display.drawCircle(45, 7, 6, SSD1306_WHITE);
    }

    // draw water level
//    display.setTextSize(1);
//    display.setCursor(78, 1);
//    display.print(" " + String(int(fill_level)) + "%");

    // draw temperature
    if (receivedChars[14] && receivedChars[15] && receivedChars[16]) {
      display.setTextSize(3);
      display.setCursor(1, 20);
      if (String(receivedChars[14]) != "0") {
        display.print(String(receivedChars[14]));
      }
      display.print(String(receivedChars[15]));
      display.print(String(receivedChars[16]));
      display.print((char)247);
      if (String(receivedChars[14]) == "0") {
        display.print("C");
      }
    }
    // draw steam temperature
    if (receivedChars[6] && receivedChars[7] && receivedChars[8]) {
      display.setTextSize(2);
      display.setCursor(1, 48);
      if (String(receivedChars[6]) != "0") {
        display.print(String(receivedChars[6]));
      }
      display.print(String(receivedChars[7]));
      display.print(String(receivedChars[8]));
      display.print((char)247);
      display.print("C");
    }
    // draw shot count
    display.setCursor(78, 56);
    display.setTextSize(1);
    display.print(" # " + String(shotCount));
    display.display(); // make changes effective
  }
}

/*
 * Write data to influx buffer
 */
void updateInflux() {

  sensor.clearFields();

  // mode: coffee or vapor/steam
  String mode = String(receivedChars[0]);
  sensor.addField("mode", mode);
  // steam temperature
  int steamtemp = String(String(receivedChars[6]) + String(receivedChars[7]) + String(receivedChars[8])).toInt();
  sensor.addField("steam_temp", steamtemp);
  // target steam temperature
  int targettemp = String(String(receivedChars[10]) + String(receivedChars[11]) + String(receivedChars[12])).toInt();
  sensor.addField("target_steam_temp", targettemp);
  // hx temperature
  int hxtemp = String(String(receivedChars[14]) + String(receivedChars[15]) + String(receivedChars[16])).toInt();
  sensor.addField("hx_temp", hxtemp);
  // fast heating countdown
  int heatcd = String(String(receivedChars[18]) + String(receivedChars[19]) + String(receivedChars[20]) + String(receivedChars[21])).toInt();
  sensor.addField("fast_heat", heatcd);
  // heating on or off
  String heating = "off";
  if ((receivedChars[23]) && (String(receivedChars[23]) == "1")) {
    heating = "on";
  }
  sensor.addField("heating", heating);
  // pump running or not
  int pump = 0;
  if (pumpRunning) {
    pump = 1;
  }
  sensor.addField("pump", pump);

  sensor.addField("shotCount", shotCount);

  // write point to buffer
  if (!influx_client.writePoint(sensor)) {
    Serial.print("InfluxDB write failed: ");
    Serial.println(influx_client.getLastErrorMessage());
  }
}
