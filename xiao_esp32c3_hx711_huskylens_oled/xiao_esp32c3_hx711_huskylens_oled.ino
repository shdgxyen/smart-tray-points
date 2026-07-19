#include <Wire.h>
#include "DFRobot_HuskylensV2.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Preferences.h>

// Seeed Studio XIAO ESP32C3 default wiring:
// HX711 DOUT -> D2, HX711 SCK -> D3
// OLED SDA -> D4, OLED SCL -> D5
// HuskyLens I2C: SDA -> D4, SCL -> D5
// OLED keys: K1 -> D6, K2 -> D7, K3 -> D8, K4 -> D10.
// The keys share the OLED module GND; no separate key GND wiring is needed.
static const int PIN_HX711_DOUT = D2;
static const int PIN_HX711_SCK  = D3;
static const int PIN_I2C_SDA    = D4;
static const int PIN_I2C_SCL    = D5;
static const int PIN_KEY1       = D6;
static const int PIN_KEY2       = D7;
static const int PIN_KEY3       = D8;
static const int PIN_KEY4       = D10;

static const uint8_t OLED_ADDR = 0x3C;
static const uint8_t HUSKYLENS_I2C_ADDR = 0x50;
static const int OLED_WIDTH = 128;
static const int OLED_HEIGHT = 64;

// Tune these values after the hardware is assembled.
static const float CALIBRATION_FACTOR = -372.635010f; // Calibrated with a 200 g weight.
static const float LOAD_CELL_CAPACITY_G = 5000.0f; // 5 kg load cell full-scale capacity.
static const float LOAD_CELL_WARN_G = LOAD_CELL_CAPACITY_G * 0.95f;
static const float LEFTOVER_FREE_G = 20.0f;
static const float LEFTOVER_WARN_G = 80.0f;
static const float LEFTOVER_HIGH_G = 150.0f;
static const int SCORE_START = 100;
static const int PENALTY_WARN = 5;
static const int PENALTY_HIGH = 10;
static const int PENALTY_MAX = 20;
static const unsigned long LOOP_DELAY_MS = 50;
static const unsigned long HX711_TIMEOUT_MS = 1200;
static const uint32_t BUTTON_DEBOUNCE_US = 30000;
static const uint8_t HUSKYLENS_INIT_TRIES = 5;

HuskylensV2 huskylens;
Adafruit_SSD1306 display(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);
Preferences prefs;

enum SystemState {
  WAIT_FACE,
  READY_TO_START,
  EATING,
  RESULT
};

SystemState state = WAIT_FACE;

bool huskylensReady = false;
int currentFaceId = -1;
long hx711TareOffset = 0;
float startWeightG = 0.0f;
float remainingWeightG = 0.0f;
float eatenWeightG = 0.0f;
float lastWeightG = 0.0f;
int lastPenalty = 0;
int lastScore = SCORE_START;

struct ButtonState {
  int pin;
  bool idleLevel;
  bool wasPressed;
};

struct ButtonEvents {
  bool k1;
  bool k2;
  bool k3;
  bool k4;
};

ButtonState key1 = {PIN_KEY1, HIGH, false};
ButtonState key2 = {PIN_KEY2, HIGH, false};
ButtonState key3 = {PIN_KEY3, HIGH, false};
ButtonState key4 = {PIN_KEY4, HIGH, false};

volatile bool key1Pending = false;
volatile bool key2Pending = false;
volatile bool key3Pending = false;
volatile bool key4Pending = false;
volatile bool key1IdleLevel = HIGH;
volatile bool key2IdleLevel = HIGH;
volatile bool key3IdleLevel = HIGH;
volatile bool key4IdleLevel = HIGH;
volatile uint32_t key1LastInterruptUs = 0;
volatile uint32_t key2LastInterruptUs = 0;
volatile uint32_t key3LastInterruptUs = 0;
volatile uint32_t key4LastInterruptUs = 0;

String scoreKey(int faceId) {
  return "s" + String(faceId);
}

int getScore(int faceId) {
  String key = scoreKey(faceId);
  return prefs.getInt(key.c_str(), SCORE_START);
}

void setScore(int faceId, int score) {
  String key = scoreKey(faceId);
  prefs.putInt(key.c_str(), score);
}

void recordLastSession(int faceId, float remainingWeightG, float eatenWeightG, int penalty, int score) {
  prefs.putInt("last_face", faceId);
  prefs.putFloat("last_left", remainingWeightG);
  prefs.putFloat("last_grams", eatenWeightG);
  prefs.putInt("last_penalty", penalty);
  prefs.putInt("last_score", score);
}

void setupHx711Pins() {
  pinMode(PIN_HX711_SCK, OUTPUT);
  digitalWrite(PIN_HX711_SCK, LOW);
  pinMode(PIN_HX711_DOUT, INPUT);
}

void IRAM_ATTR latchKeyInterrupt(int pin, volatile bool &idleLevel, volatile bool &pending, volatile uint32_t &lastInterruptUs) {
  uint32_t nowUs = micros();
  if ((uint32_t)(nowUs - lastInterruptUs) < BUTTON_DEBOUNCE_US) {
    return;
  }

  if (digitalRead(pin) != idleLevel) {
    pending = true;
    lastInterruptUs = nowUs;
  }
}

void IRAM_ATTR onKey1Interrupt() {
  latchKeyInterrupt(PIN_KEY1, key1IdleLevel, key1Pending, key1LastInterruptUs);
}

void IRAM_ATTR onKey2Interrupt() {
  latchKeyInterrupt(PIN_KEY2, key2IdleLevel, key2Pending, key2LastInterruptUs);
}

void IRAM_ATTR onKey3Interrupt() {
  latchKeyInterrupt(PIN_KEY3, key3IdleLevel, key3Pending, key3LastInterruptUs);
}

void IRAM_ATTR onKey4Interrupt() {
  latchKeyInterrupt(PIN_KEY4, key4IdleLevel, key4Pending, key4LastInterruptUs);
}

void setupButton(ButtonState &button) {
  pinMode(button.pin, INPUT_PULLUP);
  delay(2);
  button.idleLevel = digitalRead(button.pin);
  button.wasPressed = false;
}

void setupButtons() {
  setupButton(key1);
  setupButton(key2);
  setupButton(key3);
  setupButton(key4);

  key1IdleLevel = key1.idleLevel;
  key2IdleLevel = key2.idleLevel;
  key3IdleLevel = key3.idleLevel;
  key4IdleLevel = key4.idleLevel;

  attachInterrupt(digitalPinToInterrupt(PIN_KEY1), onKey1Interrupt, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_KEY2), onKey2Interrupt, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_KEY3), onKey3Interrupt, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_KEY4), onKey4Interrupt, CHANGE);
}

bool consumePendingKey(volatile bool &pending) {
  noInterrupts();
  bool pressed = pending;
  pending = false;
  interrupts();
  return pressed;
}

bool buttonPressed(ButtonState &button, volatile bool &pending) {
  if (consumePendingKey(pending)) {
    button.wasPressed = true;
    return true;
  }

  bool pressedNow = digitalRead(button.pin) != button.idleLevel;
  if (pressedNow && !button.wasPressed) {
    button.wasPressed = true;
    return true;
  }
  if (!pressedNow) {
    button.wasPressed = false;
  }

  return false;
}

String keyRawText(ButtonState &button) {
  return String(digitalRead(button.pin)) + "/" + String(button.idleLevel);
}

void printButtonRawLevels() {
  Serial.print("Key raw/idle: K1=");
  Serial.print(keyRawText(key1));
  Serial.print(" K2=");
  Serial.print(keyRawText(key2));
  Serial.print(" K3=");
  Serial.print(keyRawText(key3));
  Serial.print(" K4=");
  Serial.println(keyRawText(key4));
}

ButtonEvents readButtonEvents() {
  ButtonEvents events = {false, false, false, false};
  events.k1 = buttonPressed(key1, key1Pending);
  events.k2 = buttonPressed(key2, key2Pending);
  events.k3 = buttonPressed(key3, key3Pending);
  events.k4 = buttonPressed(key4, key4Pending);

  if (events.k1) {
    Serial.println("K1 pressed");
  }
  if (events.k2) {
    Serial.println("K2 pressed");
  }
  if (events.k3) {
    Serial.println("K3 pressed");
  }
  if (events.k4) {
    Serial.println("K4 pressed");
  }

  return events;
}

bool hx711Ready() {
  return digitalRead(PIN_HX711_DOUT) == LOW;
}

bool waitHx711Ready(unsigned long timeoutMs) {
  unsigned long startMs = millis();
  while (millis() - startMs < timeoutMs) {
    if (hx711Ready()) {
      return true;
    }
    delay(1);
  }
  return false;
}

bool readHx711Raw(long &raw) {
  if (!waitHx711Ready(HX711_TIMEOUT_MS)) {
    return false;
  }

  unsigned long value = 0;

  noInterrupts();
  for (uint8_t i = 0; i < 24; i++) {
    digitalWrite(PIN_HX711_SCK, HIGH);
    delayMicroseconds(1);
    value <<= 1;
    digitalWrite(PIN_HX711_SCK, LOW);
    delayMicroseconds(1);
    if (digitalRead(PIN_HX711_DOUT)) {
      value++;
    }
  }

  // 25th pulse: Channel A, gain 128 for the next conversion.
  digitalWrite(PIN_HX711_SCK, HIGH);
  delayMicroseconds(1);
  digitalWrite(PIN_HX711_SCK, LOW);
  interrupts();

  if (value & 0x800000UL) {
    value |= 0xFF000000UL;
  }

  raw = (long)value;
  return true;
}

bool readHx711Average(uint8_t samples, long &average) {
  long sum = 0;
  for (uint8_t i = 0; i < samples; i++) {
    long raw = 0;
    if (!readHx711Raw(raw)) {
      return false;
    }
    sum += raw;
  }

  average = sum / samples;
  return true;
}

bool tareScale() {
  long average = 0;
  if (!readHx711Average(10, average)) {
    Serial.println("HX711 tare failed: not ready.");
    return false;
  }

  hx711TareOffset = average;
  Serial.print("HX711 tare offset=");
  Serial.println(hx711TareOffset);
  return true;
}

float readWeightGWithSamples(uint8_t samples) {
  long average = 0;
  if (!readHx711Average(samples, average)) {
    Serial.println("HX711 read failed: not ready.");
    return lastWeightG;
  }

  long netRaw = average - hx711TareOffset;
  return (float)netRaw / CALIBRATION_FACTOR;
}

float readWeightG() {
  return readWeightGWithSamples(5);
}

float clampWeightG(float value) {
  return value < 0.0f ? 0.0f : value;
}

void drawLines(const String &line1, const String &line2 = "", const String &line3 = "", const String &line4 = "") {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);

  display.setCursor(0, 0);
  display.println(line1);
  display.setCursor(0, 16);
  display.println(line2);
  display.setCursor(0, 32);
  display.println(line3);
  display.setCursor(0, 48);
  display.println(line4);

  display.display();
}

uint8_t i2cProbeError(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission();
}

bool i2cDevicePresent(uint8_t address) {
  return i2cProbeError(address) == 0;
}

void printI2CLineLevels() {
  Serial.print("I2C idle levels: SDA D4=");
  Serial.print(digitalRead(PIN_I2C_SDA));
  Serial.print(" SCL D5=");
  Serial.println(digitalRead(PIN_I2C_SCL));
}

void printI2CProbe(const char *name, uint8_t address) {
  uint8_t error = i2cProbeError(address);
  Serial.print(name);
  Serial.print(" 0x");
  if (address < 0x10) {
    Serial.print('0');
  }
  Serial.print(address, HEX);
  Serial.print(": ");
  if (error == 0) {
    Serial.println("found");
  } else {
    Serial.print("not found, Wire error=");
    Serial.println(error);
  }
}

void scanCurrentI2CBus(const char *label) {
  Serial.print("I2C scan start: ");
  Serial.println(label);
  printI2CLineLevels();

  uint8_t found = 0;
  for (uint8_t address = 1; address < 127; address++) {
    if (i2cDevicePresent(address)) {
      Serial.print("I2C device found: 0x");
      if (address < 0x10) {
        Serial.print('0');
      }
      Serial.println(address, HEX);
      found++;
    }
  }

  if (found == 0) {
    Serial.println("I2C scan: no devices found");
  }

  printI2CProbe("OLED", OLED_ADDR);
  printI2CProbe("HuskyLens2", HUSKYLENS_I2C_ADDR);
  Serial.println("I2C scan end");
}

void scanI2CBus() {
  scanCurrentI2CBus("normal D4=SDA D5=SCL");
}

void drawWaitingScreen(float nowWeightG) {
  drawLines(
    huskylensReady ? "Scan face" : "Weight mode",
    "Weight: " + String(clampWeightG(nowWeightG), 1) + " g",
    huskylensReady ? "Show learned face" : "No HuskyLens",
    "K3 tare"
  );
}

void drawWaitingScreen() {
  drawWaitingScreen(lastWeightG);
}

void drawReadyToStartScreen(float nowWeightG) {
  drawLines(
    "Face ID: " + String(currentFaceId),
    "Food: " + String(clampWeightG(nowWeightG), 1) + " g",
    "K1 start meal",
    "K4 cancel"
  );
}

void drawEatingScreen(float nowWeightG) {
  float remainingNowG = clampWeightG(nowWeightG);
  float eatenNowG = startWeightG - remainingNowG;
  if (eatenNowG < 0.0f) {
    eatenNowG = 0.0f;
  }

  String footer = "K2 finish K4 cancel";
  if (remainingNowG >= LOAD_CELL_CAPACITY_G) {
    footer = "Over 5kg limit";
  } else if (remainingNowG >= LOAD_CELL_WARN_G) {
    footer = "Near 5kg limit";
  }

  drawLines(
    "Eating ID: " + String(currentFaceId),
    "Left: " + String(remainingNowG, 1) + " g",
    "Ate: " + String(eatenNowG, 1) + " g",
    footer
  );
}

void drawResultScreen() {
  drawLines(
    "Result ID: " + String(currentFaceId),
    "Left: " + String(remainingWeightG, 1) + " g",
    "Ate: " + String(eatenWeightG, 1) + " g",
    "P:-" + String(lastPenalty) + " S:" + String(lastScore)
  );
}

void drawButtonTestScreen() {
  drawLines(
    "Key raw/idle",
    "K1 " + keyRawText(key1) + " K2 " + keyRawText(key2),
    "K3 " + keyRawText(key3) + " K4 " + keyRawText(key4),
    "Press key then B"
  );
}

int detectFaceId() {
  if (!huskylensReady) {
    return -1;
  }

  huskylens.getResult(ALGORITHM_FACE_RECOGNITION);

  if (!huskylens.available(ALGORITHM_FACE_RECOGNITION)) {
    return -1;
  }

  Result *result = huskylens.getCachedCenterResult(ALGORITHM_FACE_RECOGNITION);
  if (result == NULL) {
    return -1;
  }

  if (result->ID <= 0) {
    return -1;
  }

  return result->ID;
}

bool initHuskyLens() {
  Serial.println("Trying HuskyLens I2C on D4/D5...");
  drawLines("HuskyLens I2C", "SDA D4 / SCL D5");

  if (!i2cDevicePresent(HUSKYLENS_I2C_ADDR)) {
    Serial.println("HuskyLens2 I2C address 0x50 not found by scanner.");
  }

  for (uint8_t i = 0; i < HUSKYLENS_INIT_TRIES; i++) {
    if (huskylens.begin(Wire)) {
      huskylens.switchAlgorithm(ALGORITHM_FACE_RECOGNITION);
      delay(1000);
      Serial.println("HuskyLens 2 I2C ready, face recognition enabled");
      return true;
    }

    Serial.print("No HuskyLens I2C response, try ");
    Serial.println(i + 1);
    delay(300);
  }

  Serial.println("HuskyLens 2 skipped. Weight mode only. Check I2C protocol and wiring.");
  return false;
}

int penaltyForLeftover(float leftoverG) {
  if (leftoverG <= LEFTOVER_FREE_G) {
    return 0;
  }
  if (leftoverG <= LEFTOVER_WARN_G) {
    return PENALTY_WARN;
  }
  if (leftoverG <= LEFTOVER_HIGH_G) {
    return PENALTY_HIGH;
  }
  return PENALTY_MAX;
}

void setReadyForMeal(int faceId, float nowWeightG) {
  currentFaceId = faceId;

  Serial.print("Face detected, ID=");
  Serial.println(currentFaceId);
  Serial.println("Press K1 to start meal.");

  drawReadyToStartScreen(nowWeightG);
  state = READY_TO_START;
}

void beginEatingSession(float nowWeightG) {
  startWeightG = clampWeightG(nowWeightG);
  remainingWeightG = startWeightG;
  eatenWeightG = 0.0f;
  lastPenalty = 0;
  lastScore = getScore(currentFaceId);

  Serial.print("Meal started, face ID=");
  Serial.println(currentFaceId);
  Serial.print("Start food weight: ");
  Serial.println(startWeightG, 1);

  drawEatingScreen(nowWeightG);
  state = EATING;
}

void finishEatingSession() {
  remainingWeightG = clampWeightG(readWeightGWithSamples(15));
  eatenWeightG = startWeightG - remainingWeightG;
  if (eatenWeightG < 0.0f) {
    eatenWeightG = 0.0f;
  }

  int score = getScore(currentFaceId);
  lastPenalty = penaltyForLeftover(remainingWeightG);
  if (lastPenalty > 0) {
    score -= lastPenalty;
    if (score < 0) {
      score = 0;
    }
  }
  setScore(currentFaceId, score);
  lastScore = score;

  recordLastSession(currentFaceId, remainingWeightG, eatenWeightG, lastPenalty, lastScore);

  Serial.print("Finish face ID: ");
  Serial.println(currentFaceId);
  Serial.print("Remaining weight: ");
  Serial.println(remainingWeightG, 1);
  Serial.print("Eaten weight: ");
  Serial.println(eatenWeightG, 1);
  Serial.print("Penalty: ");
  Serial.println(lastPenalty);
  Serial.print("Score: ");
  Serial.println(lastScore);

  drawResultScreen();
  state = RESULT;
}

void resetMealState() {
  currentFaceId = -1;
  startWeightG = 0.0f;
  remainingWeightG = 0.0f;
  eatenWeightG = 0.0f;
  lastPenalty = 0;
  state = WAIT_FACE;
}

void cancelMealSession() {
  Serial.println("Meal session canceled.");
  resetMealState();
  drawWaitingScreen(lastWeightG);
}

void tareAndResetMeal() {
  bool ok = tareScale();
  lastWeightG = 0.0f;
  resetMealState();
  drawLines(ok ? "Tare done" : "Tare failed", ok ? "Plate set to 0 g" : "Check HX711");
  delay(1000);
}

void handleSerialCommands(ButtonEvents &events) {
  while (Serial.available()) {
    char command = Serial.read();

    if (command == '1' || command == 's' || command == 'S') {
      events.k1 = true;
    } else if (command == '2' || command == 'f' || command == 'F') {
      events.k2 = true;
    } else if (command == '3' || command == 't' || command == 'T') {
      events.k3 = true;
    } else if (command == '4' || command == 'c' || command == 'C') {
      events.k4 = true;
    } else if (command == 'r' || command == 'R') {
      prefs.clear();
      resetMealState();
      drawLines("Scores reset", "All data cleared");
      Serial.println("All scores and last session data cleared");
      delay(1000);
    } else if (command == 'h' || command == 'H') {
      drawLines("HuskyLens2", "Retry init...");
      huskylensReady = initHuskyLens();
    } else if (command == 'i' || command == 'I') {
      scanI2CBus();
    } else if (command == 'b' || command == 'B') {
      printButtonRawLevels();
      drawButtonTestScreen();
    }
  }
}

void handleControlEvents(const ButtonEvents &events, float nowWeightG) {
  if (events.k3) {
    if (state == EATING) {
      Serial.println("Tare ignored while eating.");
    } else {
      tareAndResetMeal();
    }
    return;
  }

  if (events.k4) {
    if (state != WAIT_FACE) {
      cancelMealSession();
    }
    return;
  }

  if (events.k1) {
    if (state == READY_TO_START && currentFaceId > 0) {
      beginEatingSession(nowWeightG);
    } else if (state == RESULT) {
      resetMealState();
      drawWaitingScreen(nowWeightG);
    }
  }

  if (events.k2 && state == EATING) {
    finishEatingSession();
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);

  prefs.begin("eat_score", false);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(100000);
  scanI2CBus();

  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    Serial.println("OLED init failed. Check wiring/address.");
    while (true) {
      delay(1000);
    }
  }
  drawLines("Booting...");

  setupHx711Pins();
  setupButtons();
  printButtonRawLevels();
  tareScale();
  lastWeightG = readWeightG();

  huskylens.retry = 1;
  huskylensReady = initHuskyLens();

  Serial.println("System ready");
  Serial.println("Serial commands: 1/S = start, 2/F = finish, 3/T = tare, 4/C = cancel, B = key test, R = reset scores, H = retry HuskyLens, I = I2C scan");
  drawWaitingScreen(lastWeightG);
}

void loop() {
  float nowWeightG = readWeightG();
  ButtonEvents events = readButtonEvents();
  handleSerialCommands(events);

  lastWeightG = nowWeightG;
  handleControlEvents(events, nowWeightG);

  switch (state) {
    case WAIT_FACE: {
      drawWaitingScreen(nowWeightG);
      int faceId = detectFaceId();
      if (faceId > 0) {
        setReadyForMeal(faceId, nowWeightG);
      }
      break;
    }

    case READY_TO_START: {
      drawReadyToStartScreen(nowWeightG);
      break;
    }

    case EATING: {
      drawEatingScreen(nowWeightG);
      break;
    }

    case RESULT: {
      drawResultScreen();
      break;
    }
  }

  delay(LOOP_DELAY_MS);
}
