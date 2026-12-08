# ESP32 Bidirectional MQTT Control & Telemetry (ESP-IDF)

An IoT firmware project built using the **ESP-IDF** framework that enables bidirectional communication between an **ESP32** and an **MQTT Broker (HiveMQ)**. The ESP32 subscribes to a topic to dynamically control LED brightness via PWM (LEDC) and simultaneously reads analog data from a potentiometer via ADC to publish real-time telemetry.

---

## Circuit Diagram

![ESP32 Circuit Diagram](circuit_diagram.png)

---

## Hardware Connections

| Component | Pin / Terminal | ESP32 GPIO / Pin | Description |
| :--- | :--- | :--- | :--- |
| **LED** | Anode (+) via Resistor | **GPIO 2** | 8-bit PWM Output (5 kHz) |
| **LED** | Cathode (-) | **GND** | Common Ground |
| **Potentiometer** | **VCC** | **3V3** | 3.3V Power Supply |
| **Potentiometer** | **GND** | **GND** | Common Ground |
| **Potentiometer** | **SIG** | **GPIO 34** | Analog Input (`ADC1_CHANNEL_6`) |

---

## MQTT Configuration

* **Broker URI:** `mqtt://broker.hivemq.com:1883`
* **Subscribe Topic (LED Brightness):** `priya/esp32/led/brightness`
  * **Payload:** Integer string from `"0"` to `"100"` (maps to 0%–100% duty cycle).
* **Publish Topic (Potentiometer Data):** `priya/esp32/sensor/pot`
  * **Payload:** Raw 12-bit ADC value (`0` to `4095`) published every 500 ms.

---

## Key Features

* **PWM LED Dimming (LEDC):** Configures Timer 0 at 5 kHz with 8-bit resolution (0–255 duty cycle) for smooth brightness transitions.
* **Oneshot ADC Sampling:** Uses the ESP-IDF `adc_oneshot` driver with `ADC_ATTEN_DB_12` attenuation to read full-scale 0–3.3V analog signals.
* **FreeRTOS Multitasking:** Runs a dedicated `send_sensor_task` at a 500 ms interval without blocking Wi-Fi or MQTT event handlers.
* **Auto-Reconnect Logic:** Automatically handles Wi-Fi drops and initializes the MQTT client upon obtaining an IP address.

---

## How to Run

### Option 1: Wokwi Simulator
1. Open [Wokwi](https://wokwi.com/) and create a new **ESP32 (ESP-IDF)** project.
2. Copy
