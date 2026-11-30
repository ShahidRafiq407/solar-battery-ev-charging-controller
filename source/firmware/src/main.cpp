// Portfolio bench build: load commands are printed over serial.
// Physical load outputs remain inputs. Use an isolated low-voltage fixture.
// Keep the public build offline unless a local test configuration is supplied.
#ifndef PORTFOLIO_ENABLE_NETWORK
#define PORTFOLIO_ENABLE_NETWORK 0
#endif
#define BLYNK_TEMPLATE_ID "YOUR_BLYNK_TEMPLATE_ID"
#define BLYNK_TEMPLATE_NAME "YOUR_BLYNK_TEMPLATE_NAME"
#define BLYNK_AUTH_TOKEN "YOUR_BLYNK_AUTH_TOKEN"

#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <Preferences.h>
#include <DHT.h>  // <-- DHT Library Add ki gayi hai

static void recordLoadCommand(uint8_t pin, uint8_t request) {
  static bool seen[64] = {};
  static uint8_t previous[64] = {};
  if (pin >= 64 || (seen[pin] && previous[pin] == request)) return;
  seen[pin] = true;
  previous[pin] = request;
  Serial.print("Load request on GPIO ");
  Serial.print(pin);
  Serial.print(": ");
  Serial.println(request);
}


char auth[] = "YOUR_AUTH";
char ssid[] = "YOUR_SSID";
char pass[] = "YOUR_PASS";

#define RELAY_PIN        27
#define SOLAR_VOLT_PIN   34
#define BATTERY_VOLT_PIN 32
#define CURRENT_PIN      35

// ─── DHT SENSOR CONFIG ───
#define DHTPIN           4      // GPIO 4
#define DHTTYPE          DHT11  // DHT 11
DHT dht(DHTPIN, DHTTYPE);

LiquidCrystal_I2C lcd(0x27, 20, 4);
Preferences preferences;

const int   ACS712_ZERO_RAW   = 2975;
const float SOLAR_RATIO       = 9.4;
const float BATTERY_RATIO     = 5.0;
const float ADC_REF_VOLTAGE   = 3.3;

float solarCalFactor     = 1.0;
float batCalFactor       = 0.997;
float currentSensitivity = 0.185;

bool isCharging              = false;
bool systemEnabled           = true;
bool headerPrinted           = false;
bool batteryDisconnectedLock = false;
bool batteryFull             = false;

int   SOC            = 0;
float SOH            = 100.0;
float totalAhCharged = 0.0;
float smoothedBatVolt = 0.0;
float solarVolt       = 0.0;
float amps            = 0.0;
String statusMsg      = "";

// DHT Variables
float temperature = 0.0;
float humidity    = 0.0;

unsigned long lastTime = 0;

BlynkTimer timer;

// ─── OVERSAMPLING ─────────────────────────────────────────────────────────────
int oversampledRead(int pin, int samples = 16) {
  long sum = 0;
  for (int i = 0; i < samples; i++) {
    sum += analogRead(pin);
    delayMicroseconds(50);
  }
  return sum / samples;
}

// ─── ADAPTIVE SMOOTHING ───────────────────────────────────────────────────────
float adaptiveSmooth(float rawValue, float smoothedValue) {
  float diff = abs(rawValue - smoothedValue);
  float alpha;
  if      (diff > 0.8)  alpha = 0.90;
  else if (diff > 0.4)  alpha = 0.60;
  else if (diff > 0.15) alpha = 0.30;
  else                  alpha = 0.10;
  return (rawValue * alpha) + (smoothedValue * (1.0 - alpha));
}

BLYNK_WRITE(V5) {
  systemEnabled = param.asInt();
}

String padString(String text, int length) {
  while ((int)text.length() < length) text += " ";
  return text;
}

// ─── DHT SENSOR READ (runs every 2000ms) ──────────────────────────────────────
void readDHT() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  
  // Update only if reading is valid (isnan checks for 'Not a Number' errors)
  if (!isnan(t)) {
    temperature = t;
  }
  if (!isnan(h)) {
    humidity = h;
  }
}

// ─── SENSOR READ + LOGIC (runs every 300ms) ───────────────────────────────────
void readSensors() {
  // -- Raw reads (oversampled) --
  float rawSolar   = (oversampledRead(SOLAR_VOLT_PIN)  / 4095.0) * ADC_REF_VOLTAGE * SOLAR_RATIO   * solarCalFactor;
  float rawBatVolt = (oversampledRead(BATTERY_VOLT_PIN)/ 4095.0) * ADC_REF_VOLTAGE * BATTERY_RATIO * batCalFactor;
  int   currentRaw = oversampledRead(CURRENT_PIN);

  solarVolt = rawSolar;

  if (smoothedBatVolt == 0.0) smoothedBatVolt = rawBatVolt;
  smoothedBatVolt = adaptiveSmooth(rawBatVolt, smoothedBatVolt);

  float currentVolt = ((currentRaw - ACS712_ZERO_RAW) / 4095.0) * ADC_REF_VOLTAGE;
  amps = currentVolt / currentSensitivity;
  if (amps < 0.15) amps = 0.0;

  // -- Ah integration --
  unsigned long currentTime = millis();
  float hoursPassed = (currentTime - lastTime) / 3600000.0;
  if (isCharging && amps > 0) totalAhCharged += (amps * hoursPassed);
  lastTime = currentTime;

  static int zeroCurrentCounter = 0;

  // ── SOC ──
  SOC = map(constrain((int)(smoothedBatVolt * 10), 105, 140), 105, 140, 0, 100);

  // ── CONTROL LOGIC ──
  
  // CASE 1: No battery physically connected (Voltage < 3.0V). Resets all locks.
  if (smoothedBatVolt < 3.0) {
    recordLoadCommand(RELAY_PIN, HIGH);
    isCharging              = false;
    batteryDisconnectedLock = false; 
    batteryFull             = false; 
    statusMsg               = "NO BATT!";
    SOC                     = 0;
    zeroCurrentCounter      = 0;
  }
  // CASE 2: Battery pulled during charge. Wait for buck capacitor to completely drain.
  else if (batteryDisconnectedLock) {
    recordLoadCommand(RELAY_PIN, HIGH);
    isCharging = false;
    statusMsg  = "NO BATT!";
    SOC        = 0;
  }
  // CASE 3: System disabled from Blynk
  else if (!systemEnabled) {
    recordLoadCommand(RELAY_PIN, HIGH);
    isCharging         = false;
    statusMsg          = "SYS OFF";
    zeroCurrentCounter = 0;
  }
  // CASE 4: No solar power
  else if (solarVolt <= 15.0) {
    recordLoadCommand(RELAY_PIN, HIGH);
    isCharging         = false;
    statusMsg          = "NO PWR";
    zeroCurrentCounter = 0;
  }
  // CASE 5: Solar available — main charging logic
  else {
    // 5a. Latch: If battery is already full, do NOT restart charging
    if (batteryFull) {
      recordLoadCommand(RELAY_PIN, HIGH);
      isCharging = false;
      statusMsg  = "BATT FULL";
    }
    // 5b. Cut-off at 14.0V
    else if (smoothedBatVolt >= 14.0 && isCharging) {
      recordLoadCommand(RELAY_PIN, HIGH);
      isCharging   = false;
      batteryFull  = true;          
      statusMsg    = "BATT FULL";
      preferences.putFloat("savedAh", totalAhCharged);
      zeroCurrentCounter = 0;
    }
    // 5c. Start charging
    else {
      if (smoothedBatVolt < 13.5 && !isCharging) {
        recordLoadCommand(RELAY_PIN, LOW);
        isCharging         = true;
        statusMsg          = "CHARGING";
        zeroCurrentCounter = 0;
      }

      // 5d. Smart disconnect detection (battery pulled while charging)
      if (isCharging) {
        if (amps == 0.0) {
          zeroCurrentCounter++;
          if (zeroCurrentCounter >= 3) {
            recordLoadCommand(RELAY_PIN, HIGH);
            isCharging = false;
            batteryDisconnectedLock = true; 
            statusMsg               = "NO BATT!";
            zeroCurrentCounter = 0;
          }
        } else {
          zeroCurrentCounter = 0;
        }
      }

      // 5e. Update display state if not charging
      if (!isCharging && !batteryDisconnectedLock) {
        statusMsg = "STANDBY";
      }
    }
  }

  // ── LCD ──
  lcd.setCursor(0, 0);
  lcd.print(padString("IN:" + String(solarVolt, 1) + "V SOC:" + String(SOC) + "%", 19));
  lcd.setCursor(19, 0);
  lcd.print(WiFi.status() == WL_CONNECTED ? "*" : " ");

  lcd.setCursor(0, 1);
  String line2 = isCharging
    ? (String(smoothedBatVolt, 2) + "V " + String(amps, 1) + "A")
    : (String(smoothedBatVolt, 2) + "V " + statusMsg);
  lcd.print(padString(line2, 20));

  // Print DHT data on Line 3 of LCD
  lcd.setCursor(0, 2);
  String line3 = "Temp: " + String(temperature, 1) + "C  Hum: " + String(humidity, 0) + "%";
  lcd.print(padString(line3, 20));

  // ── SERIAL ──
  int actualRelayState = digitalRead(RELAY_PIN);
  if (!headerPrinted) {
    Serial.println("\n-------------------------------------------------------------------------------------------------------------");
    Serial.println("IN(V)\tBAT(V)\tCURR(A)\tSOC(%)\tAh\tRELAY\tSTATUS\t\tTEMP(C)\tHUM(%)\tWIFI");
    Serial.println("-------------------------------------------------------------------------------------------------------------");
    headerPrinted = true;
  }
  Serial.print(solarVolt, 1);       Serial.print("\t");
  Serial.print(smoothedBatVolt, 2); Serial.print("\t");
  Serial.print(amps, 2);            Serial.print("\t");
  Serial.print(SOC);                Serial.print("\t");
  Serial.print(totalAhCharged, 3);  Serial.print("\t");
  Serial.print(actualRelayState == LOW ? "ON" : "OFF"); Serial.print("\t");
  Serial.print(statusMsg);          Serial.print("\t\t");
  
  // DHT Serial Print
  Serial.print(temperature, 1);     Serial.print("\t");
  Serial.print(humidity, 0);        Serial.print("\t");
  
  Serial.println(WiFi.status() == WL_CONNECTED ? "ONLINE" : "OFFLINE");

  static int lineCount = 0;
  if (++lineCount >= 20) { headerPrinted = false; lineCount = 0; }
}

// ─── BLYNK SEND (runs every 1000ms) ──────────────────────────────────────────
void sendToBlynk() {
  if (!Blynk.connected()) return;
  int relayStatus = (digitalRead(RELAY_PIN) == LOW) ? 1 : 0;
  Blynk.virtualWrite(V0, solarVolt);
  Blynk.virtualWrite(V1, smoothedBatVolt);
  Blynk.virtualWrite(V2, SOC);
  Blynk.virtualWrite(V3, amps);
  Blynk.virtualWrite(V4, statusMsg);
  Blynk.virtualWrite(V5, relayStatus);
  Blynk.virtualWrite(V6, relayStatus);
  Blynk.virtualWrite(V7, totalAhCharged);
  Blynk.virtualWrite(V8, SOH);
  
  // DHT Data Sent to Blynk
  Blynk.virtualWrite(V9, temperature); // V9 for Temperature
  Blynk.virtualWrite(V10, humidity);   // V10 for Humidity
}

void setup() {
  Serial.begin(115200);

  // ADC setup
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  pinMode(RELAY_PIN, INPUT);
  recordLoadCommand(RELAY_PIN, HIGH);

  preferences.begin("bms", false);
  totalAhCharged = preferences.isKey("savedAh") ? preferences.getFloat("savedAh", 0.0) : 0.0;

  // Initialize DHT Sensor
  dht.begin();

  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print(padString("System Starting", 20));
  delay(1000);
  lcd.clear();

  if (PORTFOLIO_ENABLE_NETWORK) { WiFi.begin(ssid, pass); }
  if (PORTFOLIO_ENABLE_NETWORK) { Blynk.config(auth); }

  lastTime = millis();

  // Split timers
  timer.setInterval(300L,  readSensors);   // sensors: fast (300ms)
  timer.setInterval(1000L, sendToBlynk);   // blynk: medium (1 sec)
  timer.setInterval(2000L, readDHT);       // DHT: slow (2 sec) to prevent sensor blocking
}

void loop() {
  timer.run();
  if (WiFi.status() == WL_CONNECTED) Blynk.run();
}