// Sprout dock test (runs on the pet's Feather ESP32 V2, dock connected by the Ethernet cable)
// Library: "HX711" by Bogdan Necula (Library Manager)
//
// Serial Monitor at 115200, line ending "Newline". Commands:
//   0        charging OFF        1   charging ON
//   t        zero the scale (tray empty)
//   z        re-zero the current reading (turns charging off for a moment)
//   s        summary: 50 samples of current and weight with min / max / average
//   h        heat test: charging on, prints current and elapsed time every 30 s (any key stops)
//   q        quiet / resume the live readout

#include "HX711.h"

// ---- pins (pet board) ----
const int I_SENSE = 34;   // INA180 output (RJ45 pin 1)
const int HX_DT   = 33;   // HX711 data   (RJ45 pin 6)
const int HX_SCK  = 7;    // HX711 clock  (RJ45 pin 3)
const int CHG_OFF = 8;    // pull LOW = charging off (RJ45 pin 7)

// ---- your calibration ----
float scaleFactor = 380.87;   // from the load cell test
const float MA_PER_MV = 1.0;  // 0.05 ohm shunt x INA180 gain 20 = 1 V per amp

HX711 scale;
int currentOffset = 0;        // ADC reading with no current (the ESP32 ADC never reads quite 0)
bool charging = true;
bool live = true;

// ---------- helpers ----------
void setCharging(bool on) {
  if (on) pinMode(CHG_OFF, INPUT);                       // released: dock's pull-up turns charging on
  else  { pinMode(CHG_OFF, OUTPUT); digitalWrite(CHG_OFF, LOW); }
  charging = on;
}

int readCurrent_mA() {
  long sum = 0;
  for (int i = 0; i < 32; i++) sum += analogReadMilliVolts(I_SENSE);
  int mV = sum / 32 - currentOffset;
  return max(0, (int)(mV * MA_PER_MV));
}

void zeroCurrent() {
  bool was = charging;
  setCharging(false);
  delay(1500);                                           // let the charger and filter settle
  long sum = 0;
  for (int i = 0; i < 64; i++) sum += analogReadMilliVolts(I_SENSE);
  currentOffset = sum / 64;
  setCharging(was);
  Serial.print("current zeroed (offset "); Serial.print(currentOffset); Serial.println(" mV)");
}

float readGrams() {
  if (!scale.wait_ready_timeout(500)) return NAN;
  return scale.get_units(5);
}

// ---------- setup / loop ----------
void setup() {
  Serial.begin(115200);
  delay(500);
  analogSetPinAttenuation(I_SENSE, ADC_11db);
  setCharging(true);

  scale.begin(HX_DT, HX_SCK);
  if (!scale.wait_ready_timeout(2000)) {
    Serial.println("HX711 not found: check dock power, the cable, and the 5 HX711 jumpers.");
  } else {
    scale.set_scale(scaleFactor);
    scale.tare(20);
    Serial.println("scale zeroed (tray should be empty)");
  }
  zeroCurrent();
  Serial.println("Commands: 0/1 charging, t zero scale, z zero current, s summary, h heat test, q quiet");
}

void loop() {
  if (Serial.available()) handle(Serial.readStringUntil('\n'));
  if (!live) return;

  float g = readGrams();
  int mA = readCurrent_mA();
  Serial.print(charging ? "[CHG ON ]  " : "[CHG OFF]  ");
  Serial.print("current: "); Serial.print(mA); Serial.print(" mA   ");
  Serial.print("weight: ");
  if (isnan(g)) Serial.print("HX711 not responding");
  else { Serial.print(g, 1); Serial.print(" g"); }
  Serial.println();
  delay(400);
}

// ---------- commands ----------
void handle(String c) {
  c.trim();
  if (c == "0") { setCharging(false); Serial.println("charging OFF"); }
  else if (c == "1") { setCharging(true); Serial.println("charging ON"); }
  else if (c == "t") { scale.tare(20); Serial.println("scale zeroed"); }
  else if (c == "z") { zeroCurrent(); }
  else if (c == "q") { live = !live; Serial.println(live ? "live readout on" : "live readout paused"); }
  else if (c == "s") { summary(); }
  else if (c == "h") { heatTest(); }
}

void summary() {
  int iMin = 99999, iMax = 0; long iSum = 0;
  float gMin = 1e9, gMax = -1e9, gSum = 0; int gN = 0;
  for (int k = 0; k < 50; k++) {
    int mA = readCurrent_mA();
    iMin = min(iMin, mA); iMax = max(iMax, mA); iSum += mA;
    float g = readGrams();
    if (!isnan(g)) { gMin = min(gMin, g); gMax = max(gMax, g); gSum += g; gN++; }
  }
  Serial.println("---- summary (50 samples) ----");
  Serial.print("charging: "); Serial.println(charging ? "ON" : "OFF");
  Serial.print("current mA  avg "); Serial.print(iSum / 50);
  Serial.print("  min "); Serial.print(iMin); Serial.print("  max "); Serial.println(iMax);
  if (gN) {
    Serial.print("weight g    avg "); Serial.print(gSum / gN, 1);
    Serial.print("  min "); Serial.print(gMin, 1); Serial.print("  max "); Serial.print(gMax, 1);
    Serial.print("  spread "); Serial.println(gMax - gMin, 1);
  }
  Serial.println("------------------------------");
}

void heatTest() {
  setCharging(true);
  Serial.println("HEAT TEST: phone on the pad, charging ON. Feel the MOSFET, shunt, Qi board and wires");
  Serial.println("every few minutes. Press Enter to stop.");
  unsigned long start = millis(), last = 0;
  while (!Serial.available()) {
    if (millis() - last >= 30000 || last == 0) {
      last = millis();
      Serial.print("t = "); Serial.print((millis() - start) / 60000.0, 1);
      Serial.print(" min   current: "); Serial.print(readCurrent_mA()); Serial.println(" mA");
    }
    delay(50);
  }
  while (Serial.available()) Serial.read();
  Serial.println("heat test stopped");
}
