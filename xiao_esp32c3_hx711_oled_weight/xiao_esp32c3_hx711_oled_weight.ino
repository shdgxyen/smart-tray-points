// XIAO ESP32C3 + HX711 + OLED weight display example.
// This version does not use any HX711 library.
//
// Wiring:
//   HX711 DT / DOUT -> XIAO D2
//   HX711 SCK / CLK -> XIAO D3
//   HX711 VCC       -> XIAO 3V3
//   HX711 GND       -> XIAO GND
//   OLED SDA        -> XIAO D4
//   OLED SCL        -> XIAO D5

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

static const int PIN_HX711_DOUT = D2;
static const int PIN_HX711_SCK = D3;
static const int PIN_I2C_SDA = D4;
static const int PIN_I2C_SCL = D5;

static const uint8_t OLED_ADDR = 0x3C;
static const int OLED_WIDTH = 128;
static const int OLED_HEIGHT = 64;

Adafruit_SSD1306 display(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);

long tareOffset = 0;
float calibrationFactor = -372.635010f;
bool streamEnabled = true;
bool oledReady = false;
unsigned long lastPrintMs = 0;

static const unsigned long PRINT_INTERVAL_MS = 500;
static const unsigned long HX711_TIMEOUT_MS = 1200;

void printHelp() {
  Serial.println();
  Serial.println("HX711 + OLED direct test commands:");
  Serial.println("  h       : help");
  Serial.println("  p       : print pin levels");
  Serial.println("  t       : tare / zero current load");
  Serial.println("  r       : read one raw sample");
  Serial.println("  c 500   : calibrate with known weight in grams, example 500g");
  Serial.println("  f -7050 : set calibration factor manually");
  Serial.println("  +       : calibration factor +10");
  Serial.println("  -       : calibration factor -10");
  Serial.println("  ]       : calibration factor +100");
  Serial.println("  [       : calibration factor -100");
  Serial.println("  s       : toggle stream on/off");
  Serial.println();
}

void drawMessage(const String &line1, const String &line2 = "", const String &line3 = "") {
  if (!oledReady) {
    return;
  }

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println(line1);
  display.setCursor(0, 22);
  display.println(line2);
  display.setCursor(0, 44);
  display.println(line3);
  display.display();
}

void drawWeight(float weightG, long netRaw) {
  if (!oledReady) {
    return;
  }

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Weight");

  display.setTextSize(2);
  display.setCursor(0, 18);
  display.print(weightG, 1);
  display.print(" g");

  display.setTextSize(1);
  display.setCursor(0, 52);
  display.print("net:");
  display.print(netRaw);

  display.display();
}

void setupHx711Pins() {
  pinMode(PIN_HX711_SCK, OUTPUT);
  digitalWrite(PIN_HX711_SCK, LOW);
  pinMode(PIN_HX711_DOUT, INPUT);
}

bool hx711Ready() {
  return digitalRead(PIN_HX711_DOUT) == LOW;
}

bool waitReady(unsigned long timeoutMs) {
  unsigned long startMs = millis();
  while (millis() - startMs < timeoutMs) {
    if (hx711Ready()) {
      return true;
    }
    delay(1);
  }
  return false;
}

bool readRawOnce(long &raw) {
  if (!waitReady(HX711_TIMEOUT_MS)) {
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

  // 25th pulse: Channel A, gain 128 for next conversion.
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

bool readAverage(uint8_t samples, long &average) {
  long sum = 0;

  for (uint8_t i = 0; i < samples; i++) {
    long raw = 0;
    if (!readRawOnce(raw)) {
      return false;
    }
    sum += raw;
  }

  average = sum / samples;
  return true;
}

void printPinLevels() {
  Serial.print("DOUT=D2 value=");
  Serial.print(PIN_HX711_DOUT);
  Serial.print(" level=");
  Serial.print(digitalRead(PIN_HX711_DOUT));
  Serial.print("   SCK=D3 value=");
  Serial.print(PIN_HX711_SCK);
  Serial.print(" level=");
  Serial.println(digitalRead(PIN_HX711_SCK));
}

void printOneRaw() {
  long raw = 0;
  if (!readRawOnce(raw)) {
    Serial.println("Read failed: DOUT did not become ready.");
    printPinLevels();
    return;
  }

  Serial.print("raw=");
  Serial.println(raw);
}

bool readWeightSnapshot(long &raw, long &avgRaw, long &netRaw, float &weightG) {
  if (!readRawOnce(raw)) {
    return false;
  }

  if (!readAverage(5, avgRaw)) {
    return false;
  }

  netRaw = avgRaw - tareOffset;
  weightG = (float)netRaw / calibrationFactor;
  return true;
}

void printReading(long raw, long avgRaw, long netRaw, float weightG) {

  Serial.print("raw=");
  Serial.print(raw);
  Serial.print("\tavg_raw=");
  Serial.print(avgRaw);
  Serial.print("\ttare=");
  Serial.print(tareOffset);
  Serial.print("\tnet_raw=");
  Serial.print(netRaw);
  Serial.print("\tweight_g=");
  Serial.print(weightG, 2);
  Serial.print("\tfactor=");
  Serial.println(calibrationFactor, 6);
}

void tareScale() {
  Serial.println("Taring... keep the scale empty and stable.");
  long avgRaw = 0;
  if (!readAverage(10, avgRaw)) {
    Serial.println("Tare failed: HX711 did not become ready.");
    drawMessage("Tare failed", "Check HX711", "DOUT/SCK");
    return;
  }

  tareOffset = avgRaw;
  Serial.print("Tare done. offset=");
  Serial.println(tareOffset);
  drawMessage("Tare done", "Weight: 0.0 g", "Ready");
}

void setCalibrationFactor(float factor) {
  if (factor == 0.0f) {
    Serial.println("Invalid factor: 0");
    return;
  }

  calibrationFactor = factor;
  Serial.print("Calibration factor set to: ");
  Serial.println(calibrationFactor, 6);
}

void calibrateWithKnownWeight(float knownWeightG) {
  if (knownWeightG <= 0.0f) {
    Serial.println("Invalid known weight. Example: c 500");
    return;
  }

  Serial.println("Calibrating... keep the known weight stable.");
  long avgRaw = 0;
  if (!readAverage(10, avgRaw)) {
    Serial.println("Calibration failed: HX711 did not become ready.");
    return;
  }

  long netRaw = avgRaw - tareOffset;
  if (netRaw == 0) {
    Serial.println("Calibration failed: net raw value is 0.");
    return;
  }

  setCalibrationFactor((float)netRaw / knownWeightG);

  Serial.print("Known weight_g=");
  Serial.print(knownWeightG, 2);
  Serial.print("\tavg_raw=");
  Serial.print(avgRaw);
  Serial.print("\tnet_raw=");
  Serial.println(netRaw);

  long raw = 0;
  long checkedAvgRaw = 0;
  long checkedNetRaw = 0;
  float checkedWeightG = 0.0f;
  if (readWeightSnapshot(raw, checkedAvgRaw, checkedNetRaw, checkedWeightG)) {
    printReading(raw, checkedAvgRaw, checkedNetRaw, checkedWeightG);
    drawWeight(checkedWeightG, checkedNetRaw);
  }
}

void handleCommand(String command) {
  command.trim();
  if (command.length() == 0) {
    return;
  }

  char action = command.charAt(0);

  if (action == 'h' || action == 'H') {
    printHelp();
  } else if (action == 'p' || action == 'P') {
    printPinLevels();
  } else if (action == 't' || action == 'T') {
    tareScale();
  } else if (action == 'r' || action == 'R') {
    printOneRaw();
  } else if (action == 's' || action == 'S') {
    streamEnabled = !streamEnabled;
    Serial.print("Stream: ");
    Serial.println(streamEnabled ? "ON" : "OFF");
  } else if (action == '+') {
    setCalibrationFactor(calibrationFactor + 10.0f);
  } else if (action == '-') {
    setCalibrationFactor(calibrationFactor - 10.0f);
  } else if (action == ']') {
    setCalibrationFactor(calibrationFactor + 100.0f);
  } else if (action == '[') {
    setCalibrationFactor(calibrationFactor - 100.0f);
  } else if (action == 'c' || action == 'C') {
    calibrateWithKnownWeight(command.substring(1).toFloat());
  } else if (action == 'f' || action == 'F') {
    setCalibrationFactor(command.substring(1).toFloat());
  } else {
    Serial.print("Unknown command: ");
    Serial.println(command);
    printHelp();
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.setTimeout(50);

  setupHx711Pins();

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  oledReady = display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
  if (oledReady) {
    drawMessage("HX711 + OLED", "Booting...", "SSD1315/SSD1306");
  } else {
    Serial.println("OLED init failed. Check address/SDA/SCL.");
  }

  Serial.println();
  Serial.println("XIAO ESP32C3 HX711 + OLED direct test");
  Serial.println("Baud: 115200");
  Serial.println("Wiring: HX711 DOUT -> D2, HX711 SCK -> D3, OLED SDA -> D4, OLED SCL -> D5");
  printPinLevels();
  printHelp();

  tareScale();
}

void loop() {
  if (Serial.available()) {
    String command = Serial.readStringUntil('\n');
    handleCommand(command);
  }

  if (millis() - lastPrintMs >= PRINT_INTERVAL_MS) {
    lastPrintMs = millis();

    long raw = 0;
    long avgRaw = 0;
    long netRaw = 0;
    float weightG = 0.0f;
    if (!readWeightSnapshot(raw, avgRaw, netRaw, weightG)) {
      Serial.println("Read failed: DOUT did not become ready.");
      drawMessage("HX711 read fail", "Check DOUT/SCK");
      return;
    }

    if (streamEnabled) {
      printReading(raw, avgRaw, netRaw, weightG);
    }
    drawWeight(weightG, netRaw);
  }
}
