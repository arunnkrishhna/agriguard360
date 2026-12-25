<img width="4032" height="2268" alt="IMG_1027 copy" src="https://github.com/user-attachments/assets/edcfc08f-cf21-4c81-8211-239d2577a543" />
# AgriGuard-360 🌱⚡
**Decentralized Two-Node Agricultural IoT & Edge AI Monitoring System**  
*🏆 3rd Prize Winner — Hardware & AI Hackathon, Dept. of Applied Electronics & Instrumentation (AEI), College of Engineering Trivandrum (CET)*

AgriGuard-360 is a low-cost, modular precision agriculture and post-harvest storage protection system built on dual **ESP32** microcontrollers. Designed around non-blocking firmware scheduling, it combines real-time field automation, silo security, cloud telemetry via **Blynk IoT**, and **Google Gemini AI** diagnostics without relying on expensive industrial PLCs.

---

## 🏗️ System Architecture

The system is divided into two independent, fault-isolated hardware nodes communicating with a unified cloud dashboard:

### 1. Node 1 — Field Sentry (Zone 1: Crop & Microclimate Automation)
* **Sensors:** Soil moisture (ADC1 calibrated), DHT11 (Temp & Humidity), BMP280 (Barometric Pressure for localized storm/ET prediction), HC-SR04 Ultrasonic (Reservoir water level), LDR, and Rain sensor.
* **Actuators:**
  * **Automated Irrigation Pump:** Relay-controlled with dry-run protection (halts if tank level < 15% or during active rainfall) and hysteresis thresholds.
  * **Protective Canopy:** 28BYJ-48 stepper motor (ULN2003 driver) that automatically deploys/retracts based on rain or high solar intensity, with manual cloud override.
* **Local UI:** Dual-display setup featuring a **1.8" SPI ST7735 TFT** (primary telemetry & status bars) and a **0.96" I2C SSD1306 OLED** (environmental metrics & emergency broadcast alerts).

### 2. Node 2 — Silo Controller (Zone 2: Post-Harvest Storage & AI Diagnostics)
* **Sensors:** MQ-6 (LPG/combustible gas detection), DHT11 (Silo thermal/humidity tracking), MPU6050 6-axis IMU (Accelerometer magnitude-based tamper/intrusion detection), and Solar generation monitoring.
* **Actuators & Security:**
  * **Dynamic Ventilation:** L298N motor driver using 20 kHz silent hardware PWM to regulate exhaust fan speed automatically when temperature or gas levels breach safe thresholds.
  * **Anti-Tamper Lock & Alarm:** Stepper-driven physical locking mechanism paired with a non-blocking piezo buzzer alert triggered upon abnormal vibration/tilt.
  * **Pest Deterrence:** Active-low relay module controllable remotely.
* **Local UI:** 0.96" I2C SSD1306 OLED displaying live silo metrics, fan PWM states, and AI safety verdicts.

---

## 🧠 Edge-to-Cloud AI Integration (Gemini API)
Node 2 integrates the **Google Gemini 1.5 Flash REST API** over HTTPS (`WiFiClientSecure` + `ArduinoJson`). Every 30 seconds, live silo telemetry (temperature, humidity, gas concentration, and tamper status) is analyzed to generate concise, actionable safety diagnostics displayed directly on the local OLED screen and synced to the mobile dashboard.

---

## ☁️ Blynk IoT Cloud Implementation & Virtual Pin Map

Both nodes synchronize in real time with **Blynk IoT** for remote monitoring, manual overrides, and system-wide broadcast alerts:

| Virtual Pin | Node | Function / Data Stream | Type |
| :--- | :--- | :--- | :--- |
| **V0 – V4** | Node 1 | Soil Moisture (%), Water Level (%), Temp (°C), Humidity (%), Pressure (hPa) | Telemetry |
| **V5 / V7** | Node 1 | Manual Pump Control / Canopy Mode (`0: Auto`, `1: Retract`, `2: Deploy`) | Control |
| **V6 / V8** | Node 1 | Sunlight Intensity (`NORMAL`/`INTENSE`) & Rain Status (`CLEAR`/`RAINING`) | Status |
| **V11 – V14** | Node 2 | Silo Temp (°C), Silo Humidity (%), LPG Gas (%), Solar Output (kWh) | Telemetry |
| **V15 / V19** | Node 2 | Tamper Alert Flag & Ventilation Fan State | Status |
| **V16 – V18** | Node 2 | Pest Relay Switch, Silo Lock Mode, & Fan Mode (`Auto`/`Manual`) | Control |
| **V20** | Node 2 | Exhaust Fan PWM Speed Slider (`0–255`) | Control |
| **V21** | Both | Emergency Broadcast Message / Gemini AI Diagnostic Feed | String Stream |

---

## ⚙️ Firmware Design Highlights
* **Non-Blocking Scheduling:** Uses `BlynkTimer` and state-machine flags (e.g., non-blocking buzzer alarm routines and relay cooldowns) instead of `delay()` loops to maintain uninterrupted Wi-Fi heartbeats.
* **Deterministic Single-Core Execution:** Avoids I2C/SPI bus collisions and race conditions between dual displays and sensors while lowering idle power draw for solar deployment.
* **ADC1 Pin Isolation:** Dedicated ADC1 channels (`GPIO 32`, `34`, `35`) prevent analog sensor dropouts caused by ESP32 Wi-Fi radio interrupts.

---

## 🛠️ Tech Stack & Libraries
* **Microcontrollers:** ESP32 DevKit V1 (x2)
* **Framework:** Arduino C++
* **Libraries:** `BlynkSimpleEsp32`, `ArduinoJson`, `Adafruit_GFX`, `Adafruit_ST7735`, `Adafruit_SSD1306`, `Adafruit_BMP280`, `Adafruit_MPU6050`, `DHT`, `Stepper`
* **Cloud & AI:** Blynk IoT Platform, Google Gemini API

---

## 👥 Contributors
* **Arun Krishna** — Embedded Firmware, Hardware Integration, & Cloud/AI Architecture
* **Sreeshanth T** — Co-Developer & System Execution
