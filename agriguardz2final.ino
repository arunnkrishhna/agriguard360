
#define BLYNK_TEMPLATE_ID "TMPL3sgvZNpcn"
#define BLYNK_TEMPLATE_NAME "AgriGuard"
#define BLYNK_AUTH_TOKEN "fbPo041qFpODd68D9Uwgkg8UfpmulYDo"

 

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>

// --- HARDWARE PINS ---
#define DHTPIN 4
#define MQ6_PIN 34           
#define SOLAR_PIN 35         
#define PEST_RELAY_PIN 18    // Active-LOW Relay
#define BUZZER_PIN 2        // 3-Pin Buzzer Signal Pin

// ULN2003 4-Wire Stepper Pins
#define IN1 19
#define IN2 13               
#define IN3_STEPPER 5       // Renamed to avoid name clash
#define IN4_STEPPER 17      // Renamed to avoid name clash

// L298N DC Motor Driver Pins (MOTOR B: OUT3 & OUT4)
#define L298N_IN3 25        // Connected to IN3 on L298N
#define L298N_IN4 26        // Connected to IN4 on L298N
#define L298N_ENB 33        // Connected to ENB on L298N (Remove Jumper!)

// PWM Configurations for ESP32
#define PWM_FREQ 20000      // 20 kHz frequency (Silent PWM - No Beeping/Humming)
#define PWM_CHANNEL 0       // PWM Channel 0
#define PWM_RESOLUTION 8    // 8-bit resolution (0-255)

// Speed Defaults
#define SPEED_AVERAGE 160   // ~63% speed for automatic triggering
#define SPEED_FULL    255   // 100% full speed

// Thresholds for Auto Cooling Mode
#define TEMP_THRESHOLD 32.0  // Turn fan ON if temp > 32.0 C
#define GAS_THRESHOLD  40    // Turn fan ON if gas > 40%

// --- CONFIGURATIONS ---
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET    -1
#define SCREEN_ADDRESS 0x3C
Adafruit_SSD1306 oled(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

Adafruit_MPU6050 mpu;

char ssid[] = "Nothing";
char pass[] = "12345678";

BlynkTimer timer;

// System Variables
float siloTemp = 0.0;
float siloHumidity = 0.0;
int gasPercent = 0;
float simkWh = 0.0;

bool pestRelayState = false; 
bool tamperDetected = false;

// Lock States: 0 = AUTO, 1 = MANUAL OPEN, 2 = MANUAL CLOSE
int lockMode = 0; 
bool isLocked = false; 

// Fan States: 0 = AUTO, 1 = MANUAL ON, 2 = MANUAL OFF
int fanMode = 0;
bool fanState = false;
int fanSpeed = SPEED_AVERAGE; // Default average speed (160)

// --- ALERT MESSAGE VARIABLES ---
String alertMessage = "";
unsigned long alertEndTime = 0;

// Cut power to stepper coils
void stopStepper() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3_STEPPER, LOW);
  digitalWrite(IN4_STEPPER, LOW);
}

// Rotates Stepper Motor
void rotateULN2003Stepper(int steps, bool clockwise) {
  for (int i = 0; i < steps; i++) {
    int stepPattern = clockwise ? (i % 4) : (3 - (i % 4));
    switch (stepPattern) {
      case 0:
        digitalWrite(IN1, HIGH); digitalWrite(IN2, LOW);  digitalWrite(IN3_STEPPER, LOW);  digitalWrite(IN4_STEPPER, LOW);
        break;
      case 1:
        digitalWrite(IN1, LOW);  digitalWrite(IN2, HIGH); digitalWrite(IN3_STEPPER, LOW);  digitalWrite(IN4_STEPPER, LOW);
        break;
      case 2:
        digitalWrite(IN1, LOW);  digitalWrite(IN2, LOW);  digitalWrite(IN3_STEPPER, HIGH); digitalWrite(IN4_STEPPER, LOW);
        break;
      case 3:
        digitalWrite(IN1, LOW);  digitalWrite(IN2, LOW);  digitalWrite(IN3_STEPPER, LOW);  digitalWrite(IN4_STEPPER, HIGH);
        break;
    }
    delay(3);
  }
  stopStepper();
}

void setLockClosed() {
  if (!isLocked) {
    rotateULN2003Stepper(512, true);
    isLocked = true;
  }
}

void setLockOpen() {
  if (isLocked) {
    rotateULN2003Stepper(512, false);
    isLocked = false;
  }
}

void triggerTamperBuzzer() {
  for (int i = 0; i < 35; i++) {
    tone(BUZZER_PIN, 2000);
    delay(100);
    noTone(BUZZER_PIN);
    delay(100);
  }
}

// L298N PWM Motor Control Functions (MOTOR B: OUT3 / OUT4)
void applyFanSpeed(int pwmVal) {
  if (pwmVal > 0) {
    digitalWrite(L298N_IN3, HIGH);
    digitalWrite(L298N_IN4, LOW);
    ledcWrite(L298N_ENB, pwmVal);
    fanState = true;
  } else {
    digitalWrite(L298N_IN3, LOW);
    digitalWrite(L298N_IN4, LOW);
    ledcWrite(L298N_ENB, 0);
    fanState = false;
  }
}

void setFanOn() {
  applyFanSpeed(fanSpeed);
}

void setFanOff() {
  applyFanSpeed(0);
}

// Blynk Controls
BLYNK_WRITE(V16) { // Pest Relay Switch
  int value = param.asInt();
  pestRelayState = (value == 1);
  digitalWrite(PEST_RELAY_PIN, pestRelayState ? LOW : HIGH);
}

BLYNK_WRITE(V17) { // Lock Mode Switch (0 = AUTO, 1 = MAN OPEN, 2 = MAN CLOSE)
  lockMode = param.asInt();
  if (lockMode == 1) setLockOpen();
  else if (lockMode == 2) setLockClosed();
}

BLYNK_WRITE(V18) { // Fan Mode Switch (0 = AUTO, 1 = MAN ON, 2 = MAN OFF)
  fanMode = param.asInt();
  if (fanMode == 1) setFanOn();
  else if (fanMode == 2) setFanOff();
}

BLYNK_WRITE(V20) { // Fan Speed Control Slider (0 - 255)
  fanSpeed = param.asInt();
  fanSpeed = constrain(fanSpeed, 0, 255);
  if (fanState) {
    applyFanSpeed(fanSpeed); // Update live speed if fan is spinning
  }
}

// BLYNK_WRITE V21: Text Input Stream for Custom OLED Alert
BLYNK_WRITE(V21) {
  alertMessage = param.asString();
  if (alertMessage.length() > 0) {
    alertEndTime = millis() + 6000; // Display alert for 6000ms (6 seconds)
  }
}

void readSensorsAndUpdateUI() {
  // 1. Read DHT11
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (!isnan(t) && !isnan(h)) {
    siloTemp = t;
    siloHumidity = h;
  }

  // 2. Read MQ-6 Gas Sensor
  int gasRaw = analogRead(MQ6_PIN);
  gasPercent = map(gasRaw, 0, 4095, 0, 100);
  gasPercent = constrain(gasPercent, 0, 100);

  // 3. Read Solar Panel
  int solarRaw = analogRead(SOLAR_PIN);
  simkWh = (solarRaw / 550.0) * 10.0; 
  simkWh = constrain(simkWh, 0.0, 10.0);

  // 4. Read MPU6050 Motion Sensors
  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);

  float accelMag = sqrt(a.acceleration.x * a.acceleration.x +
                        a.acceleration.y * a.acceleration.y +
                        a.acceleration.z * a.acceleration.z);

  bool currentTamperState = (accelMag > 11.0 || accelMag < 8.5);

  // 5. Execute Auto Lock Logic
  if (lockMode == 0) {
    if (currentTamperState) {
      if (!tamperDetected) {
        tamperDetected = true;
        setLockClosed();
        triggerTamperBuzzer();
      }
    } else {
      if (tamperDetected) {
        tamperDetected = false;
        setLockOpen();
      }
    }
  } else {
    tamperDetected = currentTamperState;
  }

  // 6. Execute Auto Fan Logic
  if (fanMode == 0) { // AUTO MODE ACTIVE
    if (siloTemp > TEMP_THRESHOLD || gasPercent > GAS_THRESHOLD) {
      setFanOn();  // Auto trigger at configured fanSpeed
    } else {
      setFanOff(); // Turn fan off
    }
  }

  // 7. Stream to Blynk
  if (Blynk.connected()) {
    Blynk.virtualWrite(V11, siloTemp);      
    Blynk.virtualWrite(V12, siloHumidity);  
    Blynk.virtualWrite(V13, gasPercent);   
    Blynk.virtualWrite(V14, simkWh);        
    Blynk.virtualWrite(V15, tamperDetected ? 1 : 0);
    Blynk.virtualWrite(V19, fanState ? 1 : 0);
  }

  // 8. Update OLED Display
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);

  // Check if an alert message is active (for 6 seconds)
  if (millis() < alertEndTime && alertMessage.length() > 0) {
    oled.setCursor(0, 0);
    oled.println(F("=== ALERT MSG ==="));
    oled.drawLine(0, 10, 128, 10, SSD1306_WHITE);
    
    oled.setTextSize(2);
    oled.setCursor(0, 22);
    oled.println(alertMessage);
  } else {
    // Normal Dashboard Display
    oled.setCursor(0, 0);
    oled.println(F("-- SILO CONTROLLER --"));
    oled.drawLine(0, 9, 128, 9, SSD1306_WHITE);

    oled.setCursor(0, 13);
    oled.print(F("Temp : ")); oled.print(siloTemp, 1); oled.println(F(" C"));

    oled.setCursor(0, 23);
    oled.print(F("Hum  : ")); oled.print(siloHumidity, 1); oled.println(F(" %"));

    oled.setCursor(0, 33);
    oled.print(F("LPG  : ")); oled.print(gasPercent); oled.println(F(" %"));

    oled.setCursor(0, 43);
    oled.print(F("Solar: ")); oled.print(simkWh, 2); oled.println(F(" kWh"));

    // Status Bar Alert
    oled.drawLine(0, 53, 128, 53, SSD1306_WHITE);
    oled.setCursor(0, 56);
    
    if (fanState) {
      oled.print(F("Fan: ON (PWM:")); 
      oled.print(fanSpeed); 
      oled.print(F(")"));
    } else if (tamperDetected) {
      oled.print(F("State: TAMPER ALERT!"));
    } else {
      oled.print(F("State: SYSTEM NORMAL"));
    }
  }

  oled.display();
}

void setup() {
  Serial.begin(115200);

  // Relay Pins
  pinMode(PEST_RELAY_PIN, OUTPUT_OPEN_DRAIN);
  digitalWrite(PEST_RELAY_PIN, HIGH); 

  // Buzzer Pin
  pinMode(BUZZER_PIN, OUTPUT);
  noTone(BUZZER_PIN);

  // Stepper Pins
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3_STEPPER, OUTPUT);
  pinMode(IN4_STEPPER, OUTPUT);
  stopStepper(); 

  // L298N Motor Driver Pins (MOTOR B: IN3 & IN4)
  pinMode(L298N_IN3, OUTPUT);
  pinMode(L298N_IN4, OUTPUT);

  // Configure ESP32 Hardware PWM for ENB pin
  ledcAttachChannel(L298N_ENB, PWM_FREQ, PWM_RESOLUTION, PWM_CHANNEL);
  setFanOff(); // Fan OFF initially

  Wire.begin(21, 22);

  if(!oled.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println(F("OLED allocation failed"));
  }
  
  if (!mpu.begin()) {
    Serial.println(F("Failed to find MPU6050 chip"));
  } else {
    mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
  }

  dht.begin();
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);

  timer.setInterval(2000L, readSensorsAndUpdateUI);
}

void loop() {
  Blynk.run();
  timer.run();
}
