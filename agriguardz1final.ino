/*
  ================================================================================
  AGRIGUARD-360 NODE 1 — MASTER CODE (ANTI-CHATTER & BROWNOUT PROTECTED)
  ================================================================================
*/

// --- BLYNK CREDENTIALS ---
#define BLYNK_TEMPLATE_ID "TMPL3sgvZNpcn"
#define BLYNK_TEMPLATE_NAME "AgriGuard Z1"
#define BLYNK_AUTH_TOKEN    "VenXxe5owWLCVhvu5nROlIUbz_sOLsNt"

// --- LIBRARIES ---
#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include <DHT.h>
#include <Adafruit_BMP280.h>
#include <Stepper.h>

// ESP32 Power System Library
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"

// --- CUSTOM 16-BIT COLOR DEFINITIONS ---
#ifndef ST7735_DARKGREY
#define ST7735_DARKGREY 0x39E7
#endif

#ifndef ST7735_DARKCYAN
#define ST7735_DARKCYAN 0x03E0
#endif

// --- TFT PINOUT (ST7735 SPI) ---
#define TFT_CS   17
#define TFT_DC   2
#define TFT_RST  15
#define TFT_MOSI 23
#define TFT_SCLK 16

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_MOSI, TFT_SCLK, TFT_RST);

// --- OLED PINOUT (SSD1306 I2C) ---
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET    -1
#define SCREEN_ADDRESS 0x3C
Adafruit_SSD1306 oled(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// --- SENSOR CONFIGURATIONS ---
#define DHTPIN 4
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

Adafruit_BMP280 bmp;
bool bmpFound = false;

#define TRIG_PIN 5
#define ECHO_PIN 18
#define TANK_DEPTH_CM 20.0

#define RELAY_PIN 26
#define PUMP_ON  LOW   
#define PUMP_OFF HIGH

#define RAIN_PIN 19
#define LDR_PIN  34
#define SOIL_POT_PIN 35
#define SOLAR_PIN 32

// --- STEPPER MOTOR CANOPY ---
#define STEPS_PER_REV 2048
#define STEPPER_IN1 13
#define STEPPER_IN2 12
#define STEPPER_IN3 14
#define STEPPER_IN4 27
Stepper canopyStepper(STEPS_PER_REV, STEPPER_IN1, STEPPER_IN3, STEPPER_IN2, STEPPER_IN4);

// --- WI-FI CREDENTIALS ---
char ssid[] = "Memslab";
char pass[] = "Mems@1234";

BlynkTimer timer;

// Global System Variables
float tempC = 0.0;
float humidity = 0.0;
float pressurehPa = 0.0;
int waterLevelPercent = 0;
bool isPumpOn = false;

bool intenseSunlight = false;
bool isRaining = false;
int soilMoisturePercent = 0;

double solarKWh = 0.0;

bool canopyDeployed = false; 
int canopyControlMode = 0;

String customBroadcastMsg = "";
bool isDisplayingCustomMsg = false;
unsigned long customMsgStartTime = 0;
const unsigned long MSG_DISPLAY_DURATION = 6000;

bool blinkState = false;

// Anti-chatter timing
unsigned long lastRelayToggleTime = 0;
const unsigned long RELAY_COOLDOWN_MS = 5000; // 5 seconds safety threshold

BLYNK_CONNECTED() {
  Blynk.syncVirtual(V5);
  Blynk.syncVirtual(V7);
}

BLYNK_WRITE(V9) {
  String msg = param.asStr();
  if (msg.length() > 0) {
    customBroadcastMsg = msg;
    isDisplayingCustomMsg = true;
    customMsgStartTime = millis();
    renderBroadcastAlertScreen();
  }
}

void setRelayState(bool turnOn) {
  // Prevent fast toggling that drops power rail
  if (millis() - lastRelayToggleTime < RELAY_COOLDOWN_MS) {
    return;
  }

  if (turnOn && !isPumpOn) {
    digitalWrite(RELAY_PIN, PUMP_ON);
    isPumpOn = true;
    lastRelayToggleTime = millis();
    if (Blynk.connected()) Blynk.virtualWrite(V5, 1);
  } else if (!turnOn && isPumpOn) {
    digitalWrite(RELAY_PIN, PUMP_OFF);
    isPumpOn = false;
    lastRelayToggleTime = millis();
    if (Blynk.connected()) Blynk.virtualWrite(V5, 0);
  }
}

void renderBroadcastAlertScreen() {
  tft.fillScreen(ST7735_BLACK);
  tft.drawRect(0, 0, 128, 160, ST7735_RED);
  tft.drawRect(2, 2, 124, 156, ST7735_YELLOW);
  
  tft.setCursor(8, 12);
  tft.setTextColor(ST7735_YELLOW, ST7735_BLACK);
  tft.setTextSize(2);
  tft.println("ALERT!");

  tft.setCursor(8, 45);
  tft.setTextColor(ST7735_WHITE, ST7735_BLACK);
  tft.setTextSize(1);
  tft.println(customBroadcastMsg);

  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 0);
  oled.println(F("SYS TEMP BACKUP"));
  oled.drawLine(0, 9, 128, 9, SSD1306_WHITE);
  oled.setCursor(0, 14); oled.print(F("Soil : ")); oled.print(soilMoisturePercent); oled.println(F("%"));
  oled.setCursor(0, 26); oled.print(F("Temp : ")); oled.print(tempC, 1); oled.println(F(" C"));
  oled.setCursor(0, 38); oled.print(F("Pump : ")); oled.println(isPumpOn ? F("ACTIVE") : F("OFF"));
  oled.setCursor(0, 50); oled.print(F("Solar: ")); oled.print(solarKWh, 2); oled.println(F(" kWh"));
  oled.display();
}

void updateDualDisplays() {
  if (isDisplayingCustomMsg) {
    if (millis() - customMsgStartTime >= MSG_DISPLAY_DURATION) {
      isDisplayingCustomMsg = false;
      tft.fillScreen(ST7735_BLACK); 
    } else {
      return; 
    }
  }

  blinkState = !blinkState;

  // Header Box
  tft.fillRect(0, 0, 128, 18, ST7735_BLUE);
  tft.setCursor(8, 5);
  tft.setTextColor(ST7735_WHITE, ST7735_BLUE);
  tft.setTextSize(1);
  tft.println("AGRIGUARD ZONE 1");

  // Soil Moisture Section
  tft.setCursor(4, 22);
  tft.setTextColor(ST7735_WHITE, ST7735_BLACK);
  tft.print("Soil Moisture:");
  
  tft.setCursor(4, 34);
  uint16_t soilColor;
  if (soilMoisturePercent < 30) soilColor = ST7735_RED;
  else if (soilMoisturePercent < 60) soilColor = ST7735_YELLOW;
  else soilColor = ST7735_GREEN;

  tft.setTextColor(soilColor, ST7735_BLACK);
  tft.setTextSize(2);
  tft.print(soilMoisturePercent); 
  tft.println("% "); 
  tft.setTextSize(1);

  int barWidth = map(soilMoisturePercent, 0, 100, 0, 120);
  barWidth = constrain(barWidth, 0, 120);
  tft.drawRect(4, 52, 120, 7, ST7735_WHITE);
  tft.fillRect(5, 53, barWidth, 5, soilColor);
  if (barWidth < 118) {
    tft.fillRect(5 + barWidth, 53, 118 - barWidth, 5, ST7735_BLACK);
  }

  tft.drawLine(0, 64, 128, 64, ST7735_DARKGREY);

  // Temp
  tft.setCursor(4, 69);
  tft.setTextColor(ST7735_WHITE, ST7735_BLACK);
  tft.print("Temp : "); 
  
  uint16_t tempColor = ST7735_CYAN;
  if (tempC >= 38.0) tempColor = ST7735_RED;
  else if (tempC >= 32.0) tempColor = ST7735_YELLOW;

  tft.setTextColor(tempColor, ST7735_BLACK);
  tft.print(tempC, 1); 
  tft.println(" C ");

  // Humidity
  tft.setCursor(4, 81);
  tft.setTextColor(ST7735_WHITE, ST7735_BLACK);
  tft.print("Hum  : "); 
  tft.setTextColor(ST7735_CYAN, ST7735_BLACK);
  tft.print(humidity, 1); 
  tft.println(" % ");

  tft.drawLine(0, 95, 128, 95, ST7735_DARKGREY);

  // Pump Badge
  tft.setCursor(4, 101);
  tft.setTextColor(ST7735_WHITE, ST7735_BLACK);
  tft.print("Pump  : ");
  if (isPumpOn) {
    tft.fillRect(52, 99, 68, 12, ST7735_GREEN);
    tft.setTextColor(ST7735_BLACK, ST7735_GREEN);
    tft.print(" RUNNING ");
  } else {
    tft.fillRect(52, 99, 68, 12, ST7735_RED);
    tft.setTextColor(ST7735_WHITE, ST7735_RED);
    tft.print(" STOPPED ");
  }

  // Canopy Badge
  tft.setCursor(4, 118);
  tft.setTextColor(ST7735_WHITE, ST7735_BLACK);
  tft.print("Canopy: ");
  if (canopyDeployed) {
    tft.setTextColor(ST7735_MAGENTA, ST7735_BLACK);
    tft.println("DEPLOYED");
  } else {
    tft.setTextColor(ST7735_CYAN, ST7735_BLACK);
    tft.println("OPEN    ");
  }

  // Bottom Status
  uint16_t statusBg = Blynk.connected() ? (blinkState ? ST7735_BLUE : ST7735_DARKCYAN) : ST7735_RED;
  tft.fillRect(0, 138, 128, 22, statusBg);
  tft.setCursor(12, 145);
  tft.setTextColor(ST7735_WHITE, statusBg);
  
  if (Blynk.connected()) {
    tft.print(blinkState ? "* SYS: ONLINE  " : "  SYS: ONLINE  ");
  } else {
    tft.print("! OFFLINE !    ");
  }

  // OLED Screen Update
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 0);
  oled.println(F("-- SECONDARY DATA --"));
  oled.drawLine(0, 10, 128, 10, SSD1306_WHITE);
  oled.setCursor(0, 14); oled.print(F("Pressure : ")); oled.print(pressurehPa, 1); oled.println(F(" hPa"));
  oled.setCursor(0, 26); oled.print(F("Reservoir: ")); oled.print(waterLevelPercent); oled.println(F("%"));
  oled.setCursor(0, 38); oled.print(F("Sunlight : ")); oled.println(intenseSunlight ? F("INTENSE") : F("NORMAL"));
  oled.setCursor(0, 50); oled.print(F("Solar    : ")); oled.print(solarKWh, 2); oled.println(F(" kWh"));
  oled.display();
}

void BLYNK_WRITE_V5_HANDLER(int pinValue) {
  if (pinValue == 1) {
    if (waterLevelPercent >= 15) {
      setRelayState(true);
    } else {
      setRelayState(false);
    }
  } else {
    setRelayState(false);
  }
}

BLYNK_WRITE(V5) { BLYNK_WRITE_V5_HANDLER(param.asInt()); }
BLYNK_WRITE(V7) { canopyControlMode = param.asInt(); }

void setCanopyPosition(bool deploy) {
  if (deploy && !canopyDeployed) {
    canopyStepper.setSpeed(12);
    canopyStepper.step(STEPS_PER_REV * 2);
    canopyDeployed = true;
    digitalWrite(STEPPER_IN1, LOW); digitalWrite(STEPPER_IN2, LOW);
    digitalWrite(STEPPER_IN3, LOW); digitalWrite(STEPPER_IN4, LOW);
  } else if (!deploy && canopyDeployed) {
    canopyStepper.setSpeed(12);
    canopyStepper.step(-STEPS_PER_REV * 2);
    canopyDeployed = false;
    digitalWrite(STEPPER_IN1, LOW); digitalWrite(STEPPER_IN2, LOW);
    digitalWrite(STEPPER_IN3, LOW); digitalWrite(STEPPER_IN4, LOW);
  }
}

void checkCanopyAutomation() {
  if (canopyControlMode == 0) {
    if (isRaining || intenseSunlight) setCanopyPosition(true);
    else setCanopyPosition(false);
  } else if (canopyControlMode == 1) setCanopyPosition(false);
  else if (canopyControlMode == 2) setCanopyPosition(true);
}

void readSoilMoistureAndAutomate() {
  int rawAnalog = analogRead(SOIL_POT_PIN);
  soilMoisturePercent = constrain(map(rawAnalog, 0, 4095, 0, 100), 0, 100);

  if (Blynk.connected()) Blynk.virtualWrite(V0, soilMoisturePercent);

  if (waterLevelPercent < 15 || isRaining) {
    setRelayState(false);
  } else {
    if (soilMoisturePercent < 30) {
      setRelayState(true);
    } else if (soilMoisturePercent > 70) {
      setRelayState(false);
    }
  }
}

void readSolarEnergy() {
  int rawSolar = analogRead(SOLAR_PIN);
  solarKWh = (rawSolar / 4095.0) * 10.0;
  solarKWh = constrain(solarKWh, 0.0, 10.0);

  if (Blynk.connected()) {
    Blynk.virtualWrite(V10, solarKWh);
  }
}

void readFieldLightAndRain() {
  isRaining = (digitalRead(RAIN_PIN) == LOW);
  intenseSunlight = (digitalRead(LDR_PIN) == LOW);

  if (Blynk.connected()) {
    Blynk.virtualWrite(V6, intenseSunlight ? "INTENSE" : "NORMAL");
    Blynk.virtualWrite(V8, isRaining ? "RAINING" : "CLEAR");
  }

  checkCanopyAutomation();
}

void readWaterLevel() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH, 30000);
  if (duration > 0) {
    float distanceCm = duration * 0.0343 / 2.0;
    waterLevelPercent = constrain((int)(((TANK_DEPTH_CM - distanceCm) / TANK_DEPTH_CM) * 100.0), 0, 100);
  } else {
    waterLevelPercent = 0;
  }

  if (Blynk.connected()) Blynk.virtualWrite(V1, waterLevelPercent);
}

void updateSystemState() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (!isnan(t) && !isnan(h)) {
    tempC = t;
    humidity = h;
  }

  if (bmpFound) pressurehPa = bmp.readPressure() / 100.0F;

  if (Blynk.connected()) {
    Blynk.virtualWrite(V2, tempC);
    Blynk.virtualWrite(V3, humidity);
    Blynk.virtualWrite(V4, pressurehPa);
  }

  updateDualDisplays();
}

void setup() {
  // Disable ESP32 internal brownout detector to prevent reset loops
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);

  Serial.begin(115200);

  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, PUMP_OFF);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(RAIN_PIN, INPUT);
  pinMode(LDR_PIN, INPUT);
  pinMode(SOIL_POT_PIN, INPUT);
  pinMode(SOLAR_PIN, INPUT);

  Wire.begin(21, 22);
  oled.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS);

  tft.initR(INITR_GREENTAB);
  tft.setRotation(2);
  tft.fillScreen(ST7735_BLACK);

  dht.begin();
  if (bmp.begin(0x76) || bmp.begin(0x77)) bmpFound = true;

  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);

  timer.setInterval(1000L, readWaterLevel);              
  timer.setInterval(1500L, readSoilMoistureAndAutomate); 
  timer.setInterval(2000L, readFieldLightAndRain);       
  timer.setInterval(2500L, readSolarEnergy);            
  timer.setInterval(3000L, updateSystemState);           
}

void loop() {
  Blynk.run();
  timer.run();
}
