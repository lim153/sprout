// Sprout load cell test (runs on the pet's Feather ESP32 V2, reads the dock's HX711 over the cable)
// Library: "HX711" by Bogdan Necula (Library Manager)
//
// Serial Monitor at 115200, line ending "Newline". Commands:
//   t        zero the scale (tray empty)
//   c 227    calibrate: put a known weight on the tray, then type c and its grams
//   s        stability check: 20 readings, prints min / max / spread
//   r        toggle raw readings on/off

#include "HX711.h"

const int HX_DT  = 33;   // HX711 data  (RJ45 pin 6)
const int HX_SCK = 7;    // HX711 clock (RJ45 pin 3)

HX711 scale;
float factor = 1.0;      // replace with your factor after calibrating
bool showRaw = false;

void setup() {
  Serial.begin(115200);
  delay(500);
  scale.begin(HX_DT, HX_SCK);

  Serial.println("Waiting for HX711...");
  if (!scale.wait_ready_timeout(2000)) {
    Serial.println("HX711 not found. Check: dock powered, cable plugged in,");
    Serial.println("5 jumpers to the HX711 (VDD, VCC, DAT, CLK, GND).");
    while (true) delay(1000);
  }

  scale.set_scale(factor);
  scale.tare(20);
  Serial.println("Zeroed. Commands: t = zero, c <grams> = calibrate, s = stability, r = raw");
}

void loop() {
  if (Serial.available()) handleCommand(Serial.readStringUntil('\n'));

  if (!scale.wait_ready_timeout(500)) {
    Serial.println("HX711 stopped responding (check cable and jumpers)");
    return;
  }

  float grams = scale.get_units(5);
  Serial.print("weight: ");
  Serial.print(grams, 1);
  Serial.print(" g");
  if (showRaw) {
    Serial.print("   raw: ");
    Serial.print(scale.read_average(3));
  }
  Serial.println();
  delay(300);
}

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd == "t") {
    scale.tare(20);
    Serial.println("zeroed");
  }
  else if (cmd.startsWith("c")) {
    float known = cmd.substring(1).toFloat();
    if (known <= 0) { Serial.println("usage: c 227   (grams of the weight on the tray)"); return; }
    scale.set_scale(1.0);
    float reading = scale.get_units(20);          // reading above zero, in raw counts
    factor = reading / known;
    scale.set_scale(factor);
    Serial.print("factor = ");
    Serial.println(factor, 2);
    Serial.println("Put this number in 'float factor =' at the top so it stays after a reset.");
  }
  else if (cmd == "s") {
    float lo = 1e9, hi = -1e9;
    for (int i = 0; i < 20; i++) {
      float g = scale.get_units(3);
      lo = min(lo, g); hi = max(hi, g);
    }
    Serial.print("min "); Serial.print(lo, 1);
    Serial.print(" g   max "); Serial.print(hi, 1);
    Serial.print(" g   spread "); Serial.print(hi - lo, 1); Serial.println(" g");
  }
  else if (cmd == "r") {
    showRaw = !showRaw;
  }
}
