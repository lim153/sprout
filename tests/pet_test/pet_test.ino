// Sprout pet test: display + servo (with feedback) + buzzer + touch, all at once
// Libraries: Adafruit ST7789 (+ Adafruit GFX), ESP32Servo
// Battery must be plugged in (the servo's power comes from it through the MiniBoost).
//
// What it does, every 2 seconds:
//   - turns the head to 30 or 150 degrees
//   - chirps the buzzer
//   - shows the commanded angle, measured angle, and touch reading on the screen
// Touch the head: the eyes turn green and it plays a happy double chirp.
// Serial Monitor at 115200 prints the same numbers.

#include <SPI.h>
#include <Adafruit_ST7789.h>
#include <ESP32Servo.h>

// ---- pins (pet board) ----
const int TFT_CS = 4, TFT_DC = 21, TFT_RST = 20, TFT_BL = 32;
const int TFT_SCK = 5, TFT_MOSI = 19;
const int SERVO_PIN = 25, SERVO_FB = 39, BOOST_EN = 13;
const int BUZZER = 26, TOUCH = 27;

// ---- your measured numbers ----
const int FB_MV_30 = 1015, FB_MV_150 = 2357;   // feedback mV at 30 and 150 degrees
int touchThreshold = 1600;                      // reading below this = touched (retest through the plastic)

Adafruit_ST7789 tft(TFT_CS, TFT_DC, TFT_RST);
Servo neck;

int targetAngle = 30;
unsigned long lastMove = 0;
bool wasTouched = false;

// Square-wave beep on the piezo (doesn't use the PWM timers, so no conflict with the servo)
void beep(int freq, int ms) {
  long halfPeriod = 500000L / freq;
  long cycles = (long)freq * ms / 1000;
  for (long i = 0; i < cycles; i++) {
    digitalWrite(BUZZER, HIGH); delayMicroseconds(halfPeriod);
    digitalWrite(BUZZER, LOW);  delayMicroseconds(halfPeriod);
  }
}

float measuredAngle() {
  long sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(SERVO_FB);
  int mv = sum / 16;
  return 30 + (mv - FB_MV_30) * 120.0 / (FB_MV_150 - FB_MV_30);
}

void drawEyes(uint16_t color) {
  tft.fillCircle(100, 95, 32, color);
  tft.fillCircle(220, 95, 32, color);
}

void drawStatus(int cmd, float meas, int touchVal, bool touched) {
  tft.fillRect(0, 160, 320, 80, ST77XX_BLACK);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(2);
  tft.setCursor(10, 168);
  tft.print("cmd "); tft.print(cmd); tft.print("  meas "); tft.print(meas, 0);
  tft.setCursor(10, 196);
  tft.print("touch "); tft.print(touchVal);
  tft.print(touched ? "  TOUCHED" : "");
  tft.setCursor(10, 222);
  float err = fabs(meas - cmd);
  tft.print(err < 15 ? "head OK" : "head off target!");
}

void setup() {
  Serial.begin(115200);
  pinMode(BUZZER, OUTPUT);

  // display
  pinMode(TFT_BL, OUTPUT); digitalWrite(TFT_BL, HIGH);
  SPI.begin(TFT_SCK, -1, TFT_MOSI, TFT_CS);   // keeps GPIO21 free for DC
  tft.init(240, 320);
  tft.setRotation(1);                          // landscape, 320 x 240
  tft.fillScreen(ST77XX_BLACK);
  drawEyes(ST77XX_YELLOW);

  // servo
  pinMode(BOOST_EN, OUTPUT);
  neck.attach(SERVO_PIN);
  neck.write(90);
  delay(100);
  digitalWrite(BOOST_EN, HIGH);                // servo power on

  beep(2000, 80); delay(60); beep(2600, 80);   // startup chirp
  Serial.println("pet test running");
}

void loop() {
  // every 2 s: move the head, chirp, update the screen
  if (millis() - lastMove > 2000) {
    lastMove = millis();
    targetAngle = (targetAngle == 30) ? 150 : 30;
    neck.write(targetAngle);
    beep(2000, 60);
  }

  int t = touchRead(TOUCH);
  bool touched = t < touchThreshold;
  if (touched && !wasTouched) {               // just touched
    drawEyes(ST77XX_GREEN);
    beep(2400, 70); delay(50); beep(3000, 90);
  }
  if (!touched && wasTouched) drawEyes(ST77XX_YELLOW);
  wasTouched = touched;

  static unsigned long lastDraw = 0;
  if (millis() - lastDraw > 500) {
    lastDraw = millis();
    float meas = measuredAngle();
    drawStatus(targetAngle, meas, t, touched);
    Serial.print("cmd "); Serial.print(targetAngle);
    Serial.print("  meas "); Serial.print(meas, 1);
    Serial.print("  touch "); Serial.println(t);
  }
}
