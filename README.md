# Dual-Lane Smart Toll Gate & Live Lane Guidance System

An embedded IoT mini-project built on **NodeMCU V3 (ESP8266)** that automates cashless toll collection via RFID balance verification while simultaneously guiding approaching vehicles to the less crowded lane using dual I2C OLED displays.

## Key Features
- **Independent Dual-OLED Control (Same `0x3C` Address):** Drives two SSD1306 OLED displays on a single ESP8266 without an external I2C multiplexer by dynamically switching `SDA` pins (`D2` and `TX/GPIO1`) while sharing `SCL (D1)`.
- **Automated RFID Toll & Balance Verification:** Reads MFRC522 RFID tags, checks balance against a Rs. 50 toll fee, deducts payment on valid passes, and blocks low-balance or unregistered tags with buzzer alerts.
- **Debounced Vehicle Counting & Live Lane Guidance:** Uses filtered HW-201 IR sensing to count vehicles entering Lane 1 without false flicker, displays live lane status on the upstream OLED, and decrements automatically when a vehicle passes the gate.
- **Smooth Barrier Actuation:** Uses ramped SG90 micro servo sweeps powered via the direct 5V `VU` pin to prevent voltage brownouts.

## Hardware Components
- NodeMCU V3 (ESP8266 ESP-12E, CH340G)
- 2 × 0.96" I2C OLED Displays (SSD1306, 128×64)
- MFRC522 13.56 MHz RFID Reader + Card & Keyfob Tags
- HW-201 IR Obstacle Avoidance Sensor
- SG90 Micro Servo Motor
- 5V Active Buzzer
- Breadboards & Jumper Wires

## Pin Connections

| Component | Module Pin | NodeMCU V3 Pin |
| :--- | :--- | :--- |
| **OLED 1 (Toll Gate)** | `SCL` / `SDA` | `D1` / `D2` |
| **OLED 2 (Lane Guidance)** | `SCL` / `SDA` | `D1` / `TX (GPIO 1)` |
| **MFRC522 RFID** | `SDA` / `SCK` / `MISO` / `MOSI` | `D4` / `D5` / `D6` / `D7` |
| **MFRC522 RFID** | `3.3V` & `RST` / `GND` | `3.3V` Rail / `GND` Rail |
| **Lane 1 IR Sensor** | `OUT` / `VCC` / `GND` | `D0` / `3.3V` / `GND` |
| **SG90 Servo** | `Signal` / `VCC` / `GND` | `D3` / `VU (5V)` / `G` |
| **Active Buzzer** | `+` / `-` | `D8` / `GND` |

## Repository Contents
- **Source Code:** [View Arduino Sketch](smart-toll-gate-nodeMCU/code)
- **Documentation (Synopsis & Presentation):** [View Docs](smart-toll-gate-nodeMCU/docs)
- **Demo Video:** [Watch Working Demo](smart-toll-gate-nodeMCU/video/mini_project_demo.mp4)
- **Hardware Photos:** [View All Photos](smart-toll-gate-nodeMCU/images/set%20up)

## Prototype Preview
![Hardware Setup 1](smart-toll-gate-nodeMCU/images/set%20up/WhatsApp%20Image%202026-12-17%20at%2010.21.27%20PM.jpeg)
![Hardware Setup 2](smart-toll-gate-nodeMCU/images/set%20up/WhatsApp%20Image%202026-12-17%20at%2010.21.28%20PM.jpeg)

## How to Run
1. Wire all modules as shown in the pin table above.
2. Install the ESP8266 board package and libraries (`MFRC522`, `Adafruit GFX`, `Adafruit SSD1306`, `Wire`, `SPI`, `Servo`) in Arduino IDE.
3. Upload the `.ino` file from `smart-toll-gate-nodeMCU/code` to NodeMCU V3 *(temporarily unplug OLED 2's `TX` wire during upload, then reconnect and press `RST`)*.
4. Tap the first RFID tag to register the valid balance card (Rs. 500) and the second tag for the low-balance card (Rs. 20).

## Project Credits
*Department of Electronics and Communication Engineering, Sir M. Visvesvaraya Institute of Technology (VTU), Bengaluru*

- **Seelam Venkata Chaitra (1MV24EC078):** Complete hardware setup, circuit integration, sensor/servo debugging, firmware integration, and final presentation edits
- **Priya M A (1MV24EC062) & Tejaswini G (1MV24EC089):** Documentation and project support
- **Sindhu H S (1MV25EC413):** Presentation support
- **Project Guide:** Prof. Shalini P, Associate Professor, Dept. of ECE
-
