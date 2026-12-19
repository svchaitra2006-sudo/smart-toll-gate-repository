// ============================================================
// Dual-OLED Smart Toll Gate & Lane 1 Car Counter (NodeMCU V3)
// ============================================================
// Hardware Pin Map:
//   OLED 1 (Breadboard - RFID Toll)  : SCL -> D1, SDA -> D2
//   OLED 2 (Pre-Division - Traffic)  : SCL -> D1, SDA -> TX (GPIO 1)
//   MFRC522 RFID Reader              : SDA -> D4, SCK -> D5, MISO -> D6,
//                                      MOSI -> D7, RST -> 3.3V, 3.3V -> 3.3V, GND -> GND
//   Lane 1 IR Sensor (Toll Gate)     : OUT -> D0, VCC -> 3.3V, GND -> GND
//   Lane 2 IR Sensor                 : Ignored in code (Always 0 / FREE)
//   SG90 Micro Servo                 : Signal (Orange) -> D3,
//                                      VCC (Red) -> VU (5V), GND (Brown) -> G
//   Active Buzzer                    : (+) -> D8, (-) -> GND
// ============================================================

#include <Wire.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Servo.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// --- OLED Configuration ---
#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 64
#define OLED_ADDRESS  0x3C

#define OLED_SCL   D1   // Shared SCL for BOTH OLEDs (GPIO 5)
#define OLED1_SDA  D2   // OLED 1 (Breadboard: RFID Toll) SDA (GPIO 4)
#define OLED2_SDA  1    // OLED 2 (Lane Count & Guidance) SDA -> TX (GPIO 1)

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1, 100000UL, 100000UL);

// --- Pin Definitions ---
#define SS_PIN       D4
#define RST_PIN      MFRC522::UNUSED_PIN  // RST connected directly to 3.3V rail
#define IR_LANE1_PIN D0
#define SERVO_PIN    D3
#define BUZZER_PIN   D8

// --- Auto-Registered 2-Tag Balance System ---
// 1st unique tag tapped after power-on (White Card)  -> Rs.500 (Car Can Pass)
// 2nd unique tag tapped after power-on (Blue Keyfob) -> Rs.20  (Not Enough Balance)
const int NUM_CARDS = 2;
String cardUIDs[NUM_CARDS]     = { "", "" };
int    cardBalances[NUM_CARDS] = { 500, 20 };
const int TOLL_FEE = 50;

// --- Servo Angles (Swap 15 and 105 if your gate arm moves backwards) ---
const int GATE_CLOSED = 15;
const int GATE_OPEN   = 105;

MFRC522 mfrc522(SS_PIN, RST_PIN);
Servo gateServo;

// --- Lane Car Counters ---
int lane1Count = 0;           // Counts cars entering Lane 1; holds count after car passes IR
const int lane2Count = 0;     // Lane 2 kept fixed at 0 (FREE) since 2nd IR is unused

// --- Anti-Flicker Edge Detection for Lane 1 IR ---
bool lane1SensorActive = false;   // Debounced state: true while car is in front of IR
bool rawLane1Last      = false;
unsigned long lane1ChangeStart = 0;
unsigned long lastCountTime    = 0;

const unsigned long ENTER_STABLE_MS = 120;  // Car must block IR for 120ms to count +1
const unsigned long CLEAR_STABLE_MS = 450;  // IR must be clear for 450ms before next car can count
const unsigned long COUNT_GAP_MS    = 700;  // Minimum gap between two consecutive car counts

unsigned long lastRfidScanTime = 0;
unsigned long lastRfidRefresh  = 0;
const unsigned long RFID_COOLDOWN_MS = 1000;

// ============================================================
// I2C Bus Switching Between OLED 1 and OLED 2
// ============================================================
void selectOLED1() {
  pinMode(OLED2_SDA, INPUT_PULLUP);
  Wire.begin(OLED1_SDA, OLED_SCL);
  Wire.setClock(100000UL);
  delay(2);
}

void selectOLED2() {
  pinMode(OLED1_SDA, INPUT_PULLUP);
  Wire.begin(OLED2_SDA, OLED_SCL);
  Wire.setClock(100000UL);
  delay(2);
}

// ============================================================
// Smooth Servo Movement
// ============================================================
void moveServoSmooth(int fromAngle, int toAngle) {
  gateServo.attach(SERVO_PIN, 500, 2400);
  if (fromAngle < toAngle) {
    for (int pos = fromAngle; pos <= toAngle; pos += 3) {
      gateServo.write(pos);
      delay(15);
    }
  } else {
    for (int pos = fromAngle; pos >= toAngle; pos -= 3) {
      gateServo.write(pos);
      delay(15);
    }
  }
  gateServo.write(toAngle);
  delay(250);
}

// ============================================================
// Re-Initialize MFRC522 So Repeat Scans & 2nd Tag Never Freeze
// ============================================================
void reinitRFID() {
  SPI.begin();
  mfrc522.PCD_Init();
  mfrc522.PCD_SetAntennaGain(mfrc522.RxGain_max);
  delay(30);
}

// ============================================================
// Setup
// ============================================================
void setup() {
  // Do NOT call Serial.begin() because TX (GPIO 1) drives OLED 2 SDA
  pinMode(OLED1_SDA, INPUT_PULLUP);
  pinMode(OLED2_SDA, INPUT_PULLUP);
  delay(100);

  // Initialize OLED 1 (RFID Toll Screen)
  selectOLED1();
  display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS, false, false);
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(12, 20);
  display.println("SMART TOLL SYSTEM");
  display.setCursor(16, 36);
  display.println("TESTING GATE...");
  display.display();

  // Initialize OLED 2 (Lane Count & Guidance Screen)
  selectOLED2();
  display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS, false, false);
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(16, 26);
  display.println("LANE COUNTER ON");
  display.display();

  // Initialize Lane 1 IR Sensor & Buzzer
  pinMode(IR_LANE1_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  // Startup Servo Self-Test (Opens and Closes Once Immediately)
  gateServo.attach(SERVO_PIN, 500, 2400);
  gateServo.write(GATE_CLOSED);
  delay(300);
  moveServoSmooth(GATE_CLOSED, GATE_OPEN);
  delay(500);
  moveServoSmooth(GATE_OPEN, GATE_CLOSED);
  gateServo.detach();

  // Initialize MFRC522 RFID Reader
  reinitRFID();

  // Read initial Lane 1 IR state so startup doesn't falsely count
  lane1SensorActive = (digitalRead(IR_LANE1_PIN) == LOW);
  rawLane1Last      = lane1SensorActive;
  lane1ChangeStart  = millis();
  lastRfidRefresh   = millis();

  // Show initial screens on both OLEDs
  showTollReadyScreen(lane1SensorActive);
  showLaneCountScreen();
}

// ============================================================
// Main Loop
// ============================================================
void loop() {
  unsigned long now = millis();

  // ----------------------------------------------------------
  // 1. Lane 1 IR Car Counter (Counts Once Per Car & Holds Count)
  // ----------------------------------------------------------
  // HW-201 outputs LOW when a car is in front of the sensor
  bool rawLane1 = (digitalRead(IR_LANE1_PIN) == LOW);

  if (rawLane1 != rawLane1Last) {
    rawLane1Last = rawLane1;
    lane1ChangeStart = now;
  }

  // Case A: New car entered sensing range (was clear, now steadily blocked)
  if (!lane1SensorActive && rawLane1 && (now - lane1ChangeStart >= ENTER_STABLE_MS)) {
    lane1SensorActive = true;

    if (now - lastCountTime >= COUNT_GAP_MS) {
      lane1Count++;
      lastCountTime = now;
      showLaneCountScreen();          // Update OLED 2 with new car count
    }
    showTollReadyScreen(true);        // Tell OLED 1 a car is at the gate
  }
  // Case B: Car left sensing range (was blocked, now steadily clear)
  // Count is intentionally KEPT as-is (e.g., stays 1 or 2)
  else if (lane1SensorActive && !rawLane1 && (now - lane1ChangeStart >= CLEAR_STABLE_MS)) {
    lane1SensorActive = false;
    showTollReadyScreen(false);
  }

  // ----------------------------------------------------------
  // 2. Keep RFID Reader Awake (Auto-Refresh Every 5s When Idle)
  // ----------------------------------------------------------
  if (now - lastRfidRefresh >= 5000) {
    lastRfidRefresh = now;
    reinitRFID();
  }

  // ----------------------------------------------------------
  // 3. RFID Tag Verification & Balance Check (OLED 1 + Servo)
  // ----------------------------------------------------------
  if ((now - lastRfidScanTime > RFID_COOLDOWN_MS) &&
      mfrc522.PICC_IsNewCardPresent() &&
      mfrc522.PICC_ReadCardSerial()) {

    String scannedUID = readTagUID();
    int cardIndex = findOrRegisterCard(scannedUID);

    mfrc522.PICC_HaltA();
    mfrc522.PCD_StopCrypto1();

    if (cardIndex != -1) {
      if (cardBalances[cardIndex] >= TOLL_FEE) {
        // Enough balance -> Deduct fee, open gate, decrement Lane 1 count by 1
        cardBalances[cardIndex] -= TOLL_FEE;
        handleCarCanPass(cardBalances[cardIndex]);
      } else {
        // Not enough balance -> Keep gate closed, count stays unchanged
        handleNotEnoughBalance(cardBalances[cardIndex]);
      }
    } else {
      handleUnregisteredTag(scannedUID);
    }

    // Re-init RFID and re-sync Lane 1 IR so departing car doesn't double-count
    reinitRFID();
    lastRfidScanTime  = millis();
    lastRfidRefresh   = lastRfidScanTime;
    lastCountTime     = lastRfidScanTime;
    lane1SensorActive = (digitalRead(IR_LANE1_PIN) == LOW);
    rawLane1Last      = lane1SensorActive;
    lane1ChangeStart  = lastRfidScanTime;

    showTollReadyScreen(lane1SensorActive);
    showLaneCountScreen();
  }

  delay(25);
}

// ============================================================
// RFID Helper Functions
// ============================================================
String readTagUID() {
  String uid = "";
  for (byte i = 0; i < mfrc522.uid.size; i++) {
    if (mfrc522.uid.uidByte[i] < 0x10) uid += "0";
    uid += String(mfrc522.uid.uidByte[i], HEX);
    if (i < mfrc522.uid.size - 1) uid += " ";
  }
  uid.toUpperCase();
  return uid;
}

int findOrRegisterCard(String uid) {
  for (int i = 0; i < NUM_CARDS; i++) {
    if (cardUIDs[i] == uid) return i;
  }
  for (int i = 0; i < NUM_CARDS; i++) {
    if (cardUIDs[i] == "") {
      cardUIDs[i] = uid;   // Slot 0 = Rs.500 tag, Slot 1 = Rs.20 tag
      return i;
    }
  }
  return -1;
}

// ============================================================
// OLED 1 Actions (Toll Gate + Servo + Buzzer)
// ============================================================
void handleCarCanPass(int remainingBal) {
  // Single short confirmation beep
  digitalWrite(BUZZER_PIN, HIGH);
  delay(120);
  digitalWrite(BUZZER_PIN, LOW);

  // Update OLED 1 immediately
  selectOLED1();
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(16, 0);
  display.println("LANE 1 TOLL GATE");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  display.setCursor(22, 14);
  display.println("ENOUGH BALANCE");

  display.fillRect(8, 25, 112, 13, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);
  display.setCursor(28, 28);
  display.println("CAR CAN PASS");
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(16, 43);
  display.print("NEW BAL: Rs.");
  display.println(remainingBal);
  display.setCursor(19, 54);
  display.println("GATE OPENING...");
  display.display();

  // Car is passing through the gate -> decrease Lane 1 waiting count by 1
  if (lane1Count > 0) {
    lane1Count--;
    showLaneCountScreen();
  }

  // Rotate servo open, wait 3s for car to pass, then close
  moveServoSmooth(GATE_CLOSED, GATE_OPEN);
  delay(3000);
  moveServoSmooth(GATE_OPEN, GATE_CLOSED);
  gateServo.detach();
}

void handleNotEnoughBalance(int currentBal) {
  selectOLED1();
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(16, 0);
  display.println("LANE 1 TOLL GATE");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  display.fillRect(4, 14, 120, 13, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);
  display.setCursor(10, 17);
  display.println("NOT ENOUGH BALANCE");
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(19, 32);
  display.println("CAR CANNOT PASS");
  display.setCursor(10, 43);
  display.print("BAL: Rs.");
  display.print(currentBal);
  display.println(" (FEE 50)");
  display.setCursor(16, 54);
  display.println("PLEASE RECHARGE");
  display.display();

  // Three alert beeps (gate stays closed)
  for (int i = 0; i < 3; i++) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(200);
    digitalWrite(BUZZER_PIN, LOW);
    delay(150);
  }
  delay(1800);
}

void handleUnregisteredTag(String uid) {
  selectOLED1();
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(16, 0);
  display.println("LANE 1 TOLL GATE");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);
  display.setCursor(13, 18);
  display.println("UNREGISTERED TAG");
  display.setCursor(19, 31);
  display.println("CAR CANNOT PASS");
  display.setCursor(10, 46);
  display.println(uid);
  display.display();

  for (int i = 0; i < 3; i++) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(200);
    digitalWrite(BUZZER_PIN, LOW);
    delay(150);
  }
  delay(1800);
}

// ============================================================
// OLED 1 Idle Screen (RFID Toll Gate Only)
// ============================================================
void showTollReadyScreen(bool carAtGate) {
  selectOLED1();
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(16, 0);
  display.println("LANE 1 TOLL GATE");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  if (carAtGate) {
    display.setCursor(10, 19);
    display.println("CAR AT TOLL GATE");
  } else {
    display.setCursor(16, 19);
    display.println("WAITING FOR CAR");
  }

  display.setCursor(22, 34);
  display.println("TAP RFID CARD");
  display.setCursor(19, 50);
  display.println("TOLL FEE: Rs.50");
  display.display();
}

// ============================================================
// OLED 2 Screen (Lane 1 Car Count + Lane 2 Always Free)
// ============================================================
void showLaneCountScreen() {
  selectOLED2();
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(16, 0);
  display.println("LIVE LANE STATUS");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  // Lane 1 exact car count
  display.setCursor(6, 17);
  display.print("LANE 1: ");
  display.print(lane1Count);
  display.println(lane1Count == 1 ? " CAR" : " CARS");

  // Lane 2 fixed at 0 (FREE)
  display.setCursor(6, 30);
  display.println("LANE 2: 0 (FREE)");

  // Highlighted direction banner at bottom
  display.fillRect(4, 46, 120, 15, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);

  if (lane1Count == 0) {
    display.setCursor(19, 50);
    display.println("BOTH LANES FREE");
  } else {
    display.setCursor(16, 50);
    display.println(">> USE LANE 2 <<");
  }

  display.setTextColor(SSD1306_WHITE);
  display.display();
}