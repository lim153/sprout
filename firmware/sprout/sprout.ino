// =====================================================================
//  Sprout: a desk pet that guards your focus
//  ECE 1895 final project, Lia Mironianski
//
//  Board:     Adafruit Feather ESP32 V2
//  Libraries: Adafruit ST7789 (+ Adafruit GFX), ESP32Servo,
//             HX711 by Bogdan Necula, ArduinoJson (v7)
//
//  How it works
//    - Put your phone on the dock: Sprout notices (weight, then charging current).
//    - Tap Sprout's head to start a focus session.
//    - Pick the phone up during focus: Sprout reacts (sad, turns away by default).
//    - When focus ends, a break starts. When the break ends, Sprout is ready again.
//
//  Touch gestures on the head
//    tap          start focus (when ready), or pet Sprout
//    double tap   end the focus session early, or skip the break
//    long press   turn the settings Wi-Fi on or off
//
//  Settings app: long press the head, join Wi-Fi "Sprout" (password sprout123),
//  then open http://192.168.4.1 on your phone. Every setting lives in the
//  Config struct below, is saved in flash, and is editable from the app.
// =====================================================================

#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <ESP32Servo.h>
#include <HX711.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include "web_ui.h"

// ------------------------------ pins ---------------------------------
const int PIN_TFT_CS = 4, PIN_TFT_DC = 21, PIN_TFT_BL = 32;
const int PIN_TFT_RST = -1;   // NULLLAB 2.0" screen: reset is handled on its board (was 20 for the Adafruit screen)
const int PIN_TFT_SCK = 5, PIN_TFT_MOSI = 19;
const int PIN_SERVO = 25, PIN_SERVO_FB = 39, PIN_BOOST_EN = 13;
const int PIN_BUZZER = 26, PIN_TOUCH = 27;
const int PIN_I_SENSE = 34;               // dock current (RJ45 pin 1), 1 mV = 1 mA
const int PIN_HX_DT = 33, PIN_HX_SCK = 7; // dock load cell (RJ45 pins 6 and 3)
const int PIN_CHG_OFF = 8;                // pull LOW = dock charger off (RJ45 pin 7)
const int PIN_VBAT = 35;                  // Feather battery monitor (half of VBAT)

// ------------------------- measured constants ------------------------
const int FB_MV_30 = 1015, FB_MV_150 = 2357;   // servo feedback at 30 and 150 degrees
const char* AP_SSID = "Sprout";
const char* AP_PASS = "sprout123";             // at least 8 characters
// How far the head may turn. The wire slot allows about +-65 degrees, but the wire bundle uses some of
// that, so stay inside +-45. If the head still hits the end of its travel, narrow these further.
const int HEAD_MIN = 45, HEAD_MAX = 135;

// --------------------------- screen layout ---------------------------
const int SCR_W = 320;
const int BAR_H = 26;                      // top bar: Wi-Fi, charging, battery
const int FACE_Y0 = 28, FACE_H = 130, FACE_CY = 90;
const int TIMER_Y = 162, STATUS_Y = 216;

// ------------------------------ names --------------------------------
// The app and the saved settings use these words, so keep them in sync with web/index.html.
enum Expr : uint8_t { EX_NORMAL, EX_HAPPY, EX_SAD, EX_SURPRISED, EX_SLEEPY, EX_ANGRY, EX_LOVE, EX_FOCUS, EX_CLOSED, EX_COUNT };
const char* const EXPR_NAMES[EX_COUNT] = {"normal","happy","sad","surprised","sleepy","angry","love","focus","closed"};

enum Sound : uint8_t { SN_NONE, SN_CHIRP, SN_HAPPY, SN_SAD, SN_ALERT, SN_MELODY, SN_BOOP, SN_COUNT };
const char* const SOUND_NAMES[SN_COUNT] = {"none","chirp","happy","sad","alert","melody","boop"};

enum Move : uint8_t { MV_NONE, MV_SHAKE, MV_WIGGLE, MV_TURN_AWAY, MV_LOOK_LEFT, MV_LOOK_RIGHT, MV_SWEEP, MV_COUNT };
const char* const MOVE_NAMES[MV_COUNT] = {"none","shake","wiggle","turn_away","look_left","look_right","sweep"};

enum Event : uint8_t { EV_PLACED, EV_START, EV_PICKUP, EV_RETURN, EV_DONE, EV_BREAKDONE, EV_TAP, EV_BOOP, EV_COUNT };
const char* const EV_NAMES[EV_COUNT] = {"placed","start","pickup","return","done","break_done","tap","boop"};

enum State : uint8_t { ST_IDLE, ST_READY, ST_FOCUS, ST_BREAK };
const char* const STATE_NAMES[4] = {"idle","ready","focus","break"};

const char* const SHAPE_NAMES[4]  = {"round","square","pill","dot"};
const char* const MOUTH_NAMES[3]  = {"none","expressive","smile"};
const char* const CHARGE_NAMES[3] = {"always","focus","off"};

// ----------------------------- settings ------------------------------
struct Reaction { uint8_t expr, sound, move; uint16_t holdMs; };

struct Config {
  char name[24];
  // timer
  uint16_t focusMin, breakMin;
  bool tapToStart, autoBreak, showTimer;
  // face
  uint8_t eyeShape, eyeSize; uint16_t eyeGap; int8_t eyeY;
  uint32_t eyeColor, bgColor;
  uint8_t mouth; uint8_t blinkSec;
  uint8_t idleExpr, focusExpr;
  // moves and sound
  bool sound, lookAround; uint8_t lookRange, headSpeed; uint16_t sleepMin;
  uint16_t touchDrop;
  // dock
  uint16_t phoneMin, phoneMax, chargeMA; float scaleFactor; uint8_t chargeMode;
  // what Sprout does for each event
  Reaction rx[EV_COUNT];
};
Config cfg;

void setDefaults() {
  strlcpy(cfg.name, "Sprout", sizeof(cfg.name));
  cfg.focusMin = 25; cfg.breakMin = 5;
  cfg.tapToStart = true; cfg.autoBreak = true; cfg.showTimer = true;
  cfg.eyeShape = 0; cfg.eyeSize = 32; cfg.eyeGap = 120; cfg.eyeY = 0;
  cfg.eyeColor = 0xF2C230; cfg.bgColor = 0x000000;
  cfg.mouth = 1; cfg.blinkSec = 5;
  cfg.idleExpr = EX_NORMAL; cfg.focusExpr = EX_FOCUS;
  cfg.sound = true; cfg.lookAround = true; cfg.lookRange = 30; cfg.headSpeed = 5; cfg.sleepMin = 10;
  cfg.touchDrop = 200;
  cfg.phoneMin = 150; cfg.phoneMax = 350; cfg.chargeMA = 200; cfg.scaleFactor = 380.87f; cfg.chargeMode = 0;
  cfg.rx[EV_PLACED]    = {EX_HAPPY,     SN_CHIRP,  MV_WIGGLE,    1500};
  cfg.rx[EV_START]     = {EX_HAPPY,     SN_HAPPY,  MV_NONE,      1200};
  cfg.rx[EV_PICKUP]    = {EX_SAD,       SN_SAD,    MV_TURN_AWAY,    0};  // shown until the phone comes back
  cfg.rx[EV_RETURN]    = {EX_LOVE,      SN_HAPPY,  MV_NONE,      2000};
  cfg.rx[EV_DONE]      = {EX_HAPPY,     SN_MELODY, MV_SHAKE,     3000};
  cfg.rx[EV_BREAKDONE] = {EX_SURPRISED, SN_ALERT,  MV_NONE,      2000};
  cfg.rx[EV_TAP]       = {EX_LOVE,      SN_CHIRP,  MV_WIGGLE,    1500};
  cfg.rx[EV_BOOP]      = {EX_SURPRISED, SN_BOOP,   MV_NONE,      1200};
}

// ------------------------------ objects ------------------------------
Adafruit_ST7789 tft(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);
Servo neck;
HX711 scale;
WebServer server(80);
Preferences prefs;

// ------------------------------- state -------------------------------
unsigned long tnow = 0;
State state = ST_IDLE;
unsigned long stateT = 0, endT = 0;
bool phonePresent = false, phoneAway = false, sleeping = false;
int pickups = 0;
unsigned long lastInteraction = 0;

// display
uint16_t eye565, bg565, text565, pink565, tear565, break565;
bool faceDirty = true, barsDirty = true;
uint8_t shownExpr = 255;
uint8_t tempExpr = 255; unsigned long tempUntil = 0;
unsigned long nextBlinkT = 0, blinkUntil = 0;
char shownTimer[8] = "-", shownStatus[40] = "-";
char msgBuf[40] = ""; unsigned long msgUntil = 0;
int shownBarSig = -1;

// sensors
float grams = 0; bool hxOk = false, hxFirst = true, hxTared = false; unsigned long hxLastT = 0;
int hxGood = 0, hxBad = 0;   // counts of believable / junk readings in a row
int hxHistN = 0;
float hxPrevG = 0, hxWobble = 0;   // average change between readings: ~0.1 g with dock power, tens of g without
int currentOffset = 0; float currentMA = 0; unsigned long currentT = 0;
bool chargingOn = true, chargingDetected = false; unsigned long chargeLockUntil = 0, highCurrentT = 0, noChargeT = 0;
unsigned long phoneInT = 0, phoneOutT = 0;
int vbat = 0; bool lowBat = false; unsigned long vbatT = 0;
float stableG = 0; unsigned long stableSince = 0;

// touch
float touchBase = 0; int touchVal = 0; bool touchedNow = false, wasTouched = false, longFired = false;
unsigned long pressStart = 0, lastTapT = 0, touchT = 0; int tapCount = 0;

// head
int servoPos = 90, servoTarget = 90, restAngle = 90;
float servoPosF = 90, servoVel = 0; int lastServoUs = -1;
bool servoEnabled = true, holdAway = false;
unsigned long lastServoStep = 0, nextLookT = 0, settledT = 0, boopT = 0, boopCooldown = 0; int boopHits = 0;
struct Step { int16_t angle; uint16_t ms; };
Step mq[8]; uint8_t mqLen = 0, mqIdx = 0; bool mqWaiting = false; unsigned long mqStepT = 0;

// Wi-Fi
bool wifiOn = false; unsigned long webLastT = 0;

// =====================================================================
//  helpers
// =====================================================================
uint16_t to565(uint32_t rgb) { return ((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F); }

String colorHex(uint32_t c) { char b[8]; snprintf(b, sizeof(b), "#%06X", (unsigned)(c & 0xFFFFFF)); return String(b); }

uint32_t parseHex(const char* s, uint32_t def) {
  if (!s || s[0] != '#' || strlen(s) != 7) return def;
  return strtoul(s + 1, nullptr, 16);
}

uint8_t idxOf(const char* const* names, uint8_t n, const char* s, uint8_t def) {
  if (!s) return def;
  for (uint8_t i = 0; i < n; i++) if (strcmp(names[i], s) == 0) return i;
  return def;
}

void setMsg(const char* m, unsigned long ms) { strlcpy(msgBuf, m, sizeof(msgBuf)); msgUntil = millis() + ms; }

// =====================================================================
//  settings: JSON in and out (shared by flash storage and the app)
// =====================================================================
void configToJson(JsonDocument& d) {
  d["name"] = cfg.name;
  JsonObject t = d["timer"].to<JsonObject>();
  t["focus"] = cfg.focusMin; t["break"] = cfg.breakMin;
  t["tapToStart"] = cfg.tapToStart; t["autoBreak"] = cfg.autoBreak; t["showTimer"] = cfg.showTimer;
  JsonObject f = d["face"].to<JsonObject>();
  f["shape"] = SHAPE_NAMES[cfg.eyeShape]; f["size"] = cfg.eyeSize; f["gap"] = cfg.eyeGap; f["y"] = cfg.eyeY;
  f["eye"] = colorHex(cfg.eyeColor); f["bg"] = colorHex(cfg.bgColor);
  f["mouth"] = MOUTH_NAMES[cfg.mouth]; f["blink"] = cfg.blinkSec;
  f["idleExpr"] = EXPR_NAMES[cfg.idleExpr]; f["focusExpr"] = EXPR_NAMES[cfg.focusExpr];
  JsonObject b = d["behavior"].to<JsonObject>();
  b["sound"] = cfg.sound; b["lookAround"] = cfg.lookAround; b["lookRange"] = cfg.lookRange;
  b["headSpeed"] = cfg.headSpeed; b["sleepMin"] = cfg.sleepMin; b["touch"] = cfg.touchDrop;
  JsonObject k = d["dock"].to<JsonObject>();
  k["phoneMin"] = cfg.phoneMin; k["phoneMax"] = cfg.phoneMax; k["chargeMA"] = cfg.chargeMA;
  k["factor"] = cfg.scaleFactor; k["charge"] = CHARGE_NAMES[cfg.chargeMode];
  JsonObject r = d["reactions"].to<JsonObject>();
  for (uint8_t i = 0; i < EV_COUNT; i++) {
    JsonObject e = r[EV_NAMES[i]].to<JsonObject>();
    e["expr"] = EXPR_NAMES[cfg.rx[i].expr];
    e["sound"] = SOUND_NAMES[cfg.rx[i].sound];
    e["move"] = MOVE_NAMES[cfg.rx[i].move];
    e["hold"] = cfg.rx[i].holdMs / 1000.0;
  }
}

void configFromJson(JsonDocument& d) {
  // Anything missing keeps its current value, so the app can send just part of the settings.
  if (d["name"].is<const char*>()) {
    const char* n = d["name"];
    if (n && strlen(n) > 0) strlcpy(cfg.name, n, sizeof(cfg.name));
  }
  JsonObject t = d["timer"];
  if (!t.isNull()) {
    cfg.focusMin = constrain((int)(t["focus"] | (int)cfg.focusMin), 1, 180);
    cfg.breakMin = constrain((int)(t["break"] | (int)cfg.breakMin), 1, 60);
    cfg.tapToStart = t["tapToStart"] | cfg.tapToStart;
    cfg.autoBreak = t["autoBreak"] | cfg.autoBreak;
    cfg.showTimer = t["showTimer"] | cfg.showTimer;
  }
  JsonObject f = d["face"];
  if (!f.isNull()) {
    cfg.eyeShape = idxOf(SHAPE_NAMES, 4, f["shape"] | "", cfg.eyeShape);
    cfg.eyeSize = constrain((int)(f["size"] | (int)cfg.eyeSize), 16, 48);
    cfg.eyeGap = constrain((int)(f["gap"] | (int)cfg.eyeGap), 80, 200);
    cfg.eyeY = constrain((int)(f["y"] | (int)cfg.eyeY), -20, 20);
    cfg.eyeColor = parseHex(f["eye"] | "", cfg.eyeColor);
    cfg.bgColor = parseHex(f["bg"] | "", cfg.bgColor);
    cfg.mouth = idxOf(MOUTH_NAMES, 3, f["mouth"] | "", cfg.mouth);
    cfg.blinkSec = constrain((int)(f["blink"] | (int)cfg.blinkSec), 0, 30);
    cfg.idleExpr = idxOf(EXPR_NAMES, EX_COUNT, f["idleExpr"] | "", cfg.idleExpr);
    cfg.focusExpr = idxOf(EXPR_NAMES, EX_COUNT, f["focusExpr"] | "", cfg.focusExpr);
  }
  JsonObject b = d["behavior"];
  if (!b.isNull()) {
    cfg.sound = b["sound"] | cfg.sound;
    cfg.lookAround = b["lookAround"] | cfg.lookAround;
    cfg.lookRange = constrain((int)(b["lookRange"] | (int)cfg.lookRange), 5, 45);
    cfg.headSpeed = constrain((int)(b["headSpeed"] | (int)cfg.headSpeed), 1, 10);
    cfg.sleepMin = constrain((int)(b["sleepMin"] | (int)cfg.sleepMin), 0, 240);
    cfg.touchDrop = constrain((int)(b["touch"] | (int)cfg.touchDrop), 20, 1500);
  }
  JsonObject k = d["dock"];
  if (!k.isNull()) {
    cfg.phoneMin = constrain((int)(k["phoneMin"] | (int)cfg.phoneMin), 10, 3000);
    cfg.phoneMax = constrain((int)(k["phoneMax"] | (int)cfg.phoneMax), cfg.phoneMin + 10, 5000);
    cfg.chargeMA = constrain((int)(k["chargeMA"] | (int)cfg.chargeMA), 50, 1500);
    float fac = k["factor"] | cfg.scaleFactor;
    if (fabs(fac) > 1.0f) cfg.scaleFactor = fac;
    cfg.chargeMode = idxOf(CHARGE_NAMES, 3, k["charge"] | "", cfg.chargeMode);
  }
  JsonObject r = d["reactions"];
  if (!r.isNull()) {
    for (uint8_t i = 0; i < EV_COUNT; i++) {
      JsonObject e = r[EV_NAMES[i]];
      if (e.isNull()) continue;
      cfg.rx[i].expr = idxOf(EXPR_NAMES, EX_COUNT, e["expr"] | "", cfg.rx[i].expr);
      cfg.rx[i].sound = idxOf(SOUND_NAMES, SN_COUNT, e["sound"] | "", cfg.rx[i].sound);
      cfg.rx[i].move = idxOf(MOVE_NAMES, MV_COUNT, e["move"] | "", cfg.rx[i].move);
      float hold = e["hold"] | (cfg.rx[i].holdMs / 1000.0f);
      cfg.rx[i].holdMs = (uint16_t)constrain((int)(hold * 1000), 0, 10000);
    }
  }
}

void saveConfig() {
  JsonDocument d; configToJson(d);
  String s; serializeJson(d, s);
  prefs.putString("cfg", s);
}

void loadConfig() {
  setDefaults();
  String s = prefs.getString("cfg", "");
  if (s.length() == 0) return;
  JsonDocument d;
  DeserializationError err = deserializeJson(d, s);
  if (!err) configFromJson(d);
}

void applyConfig() {
  eye565 = to565(cfg.eyeColor);
  bg565 = to565(cfg.bgColor);
  uint8_t r = (cfg.bgColor >> 16) & 0xFF, g = (cfg.bgColor >> 8) & 0xFF, b = cfg.bgColor & 0xFF;
  float lum = (0.299f * r + 0.587f * g + 0.114f * b) / 255.0f;
  text565 = lum > 0.55f ? 0x0000 : tft.color565(205, 210, 205);   // readable on any background
  scale.set_scale(cfg.scaleFactor);
  static uint32_t lastBg = 0xFFFFFFFF;
  if (cfg.bgColor != lastBg) { tft.fillScreen(bg565); lastBg = cfg.bgColor; }   // full clear only when the background changes
  faceDirty = true; barsDirty = true;
  shownTimer[0] = '-'; shownTimer[1] = 0; shownStatus[0] = '-'; shownStatus[1] = 0;
}

// =====================================================================
//  sound (square wave on the piezo; avoids the servo's PWM timers)
// =====================================================================
void tone2(int freq, int ms) {
  long half = 500000L / freq;
  long cycles = (long)freq * ms / 1000;
  for (long i = 0; i < cycles; i++) {
    digitalWrite(PIN_BUZZER, HIGH); delayMicroseconds(half);
    digitalWrite(PIN_BUZZER, LOW);  delayMicroseconds(half);
  }
}

void playSound(uint8_t s) {
  if (!cfg.sound) return;
  switch (s) {
    case SN_CHIRP:  tone2(2400, 60); break;
    case SN_HAPPY:  tone2(2000, 70); delay(30); tone2(2600, 70); delay(30); tone2(3200, 90); break;
    case SN_SAD:    tone2(900, 160); delay(40); tone2(700, 260); break;
    case SN_ALERT:  for (int i = 0; i < 3; i++) { tone2(2800, 90); delay(80); } break;
    case SN_MELODY: tone2(2093, 110); delay(30); tone2(2637, 110); delay(30); tone2(3136, 110); delay(30); tone2(4186, 220); break;
    case SN_BOOP:   tone2(3500, 40); break;
    default: break;
  }
}

// =====================================================================
//  face drawing (web/index.html draws the same shapes for its preview)
// =====================================================================
void eyeExtents(int r, int& wr, int& hr) {
  wr = (cfg.eyeShape == 2) ? r * 2 / 3 : (cfg.eyeShape == 3) ? r / 2 : r;
  hr = (cfg.eyeShape == 3) ? r / 2 : r;
}

void eyeShapeFill(int cx, int cy, int r, uint16_t c) {
  switch (cfg.eyeShape) {
    case 1:  tft.fillRoundRect(cx - r, cy - r, 2 * r, 2 * r, r / 3, c); break;
    case 2:  tft.fillRoundRect(cx - r * 2 / 3, cy - r, r * 4 / 3, 2 * r, r * 2 / 3, c); break;
    case 3:  tft.fillCircle(cx, cy, r / 2, c); break;
    default: tft.fillCircle(cx, cy, r, c); break;
  }
}

void drawHeart(int cx, int cy, int s, uint16_t c) {
  int rr = s * 55 / 100;
  tft.fillCircle(cx - rr * 9 / 10, cy - rr * 4 / 10, rr, c);
  tft.fillCircle(cx + rr * 9 / 10, cy - rr * 4 / 10, rr, c);
  tft.fillTriangle(cx - rr * 19 / 10, cy - rr / 10, cx + rr * 19 / 10, cy - rr / 10, cx, cy + rr * 2, c);
}

void drawEye(int cx, int cy, int s, uint8_t ex, bool left) {
  int wr, hr;
  if (ex == EX_CLOSED) { eyeExtents(s, wr, hr); tft.fillRoundRect(cx - wr, cy - 3, 2 * wr, 6, 3, eye565); return; }
  if (ex == EX_LOVE) { drawHeart(cx, cy, s, pink565); return; }
  int r = (ex == EX_SURPRISED) ? s * 6 / 5 : s;
  eyeExtents(r, wr, hr);
  eyeShapeFill(cx, cy, r, eye565);
  int top = cy - hr - 2;
  switch (ex) {
    case EX_HAPPY: {
      int m = max(wr, hr) * 11 / 10;
      tft.fillCircle(cx, cy + hr * 6 / 10, m, bg565);
      tft.fillRect(cx - wr - 2, cy + hr * 6 / 10, 2 * wr + 4, hr + 2, bg565);
      break;
    }
    case EX_SAD: {
      int y2 = cy + hr / 5;
      if (left) tft.fillTriangle(cx - wr - 2, top, cx + wr + 2, top, cx - wr - 2, y2, bg565);
      else      tft.fillTriangle(cx - wr - 2, top, cx + wr + 2, top, cx + wr + 2, y2, bg565);
      if (left) {
        int tx = cx - wr * 6 / 10, ty = cy + hr + 6;
        if (ty + 6 < FACE_Y0 + FACE_H) {
          tft.fillCircle(tx, ty, 4, tear565);
          tft.fillTriangle(tx - 4, ty - 1, tx + 4, ty - 1, tx, ty - 9, tear565);
        }
      }
      break;
    }
    case EX_ANGRY: {
      int y2 = cy + hr / 5;
      if (left) tft.fillTriangle(cx - wr - 2, top, cx + wr + 2, top, cx + wr + 2, y2, bg565);
      else      tft.fillTriangle(cx - wr - 2, top, cx + wr + 2, top, cx - wr - 2, y2, bg565);
      break;
    }
    case EX_SLEEPY: tft.fillRect(cx - wr - 2, top, 2 * wr + 4, hr * 6 / 5 + 2, bg565); break;
    case EX_FOCUS:  tft.fillRect(cx - wr - 2, top, 2 * wr + 4, hr * 7 / 10 + 2, bg565); break;
    default: break;
  }
}

void drawMouth(uint8_t ex, int cy, int s) {
  if (cfg.mouth == 0) return;
  // 0 smile, 1 frown, 2 "o", 3 flat line
  int kind = 0;
  if (cfg.mouth == 1) {
    if (ex == EX_SAD || ex == EX_ANGRY) kind = 1;
    else if (ex == EX_SURPRISED) kind = 2;
    else if (ex == EX_FOCUS || ex == EX_SLEEPY || ex == EX_CLOSED) kind = 3;
  }
  int my = cy + ((ex == EX_SURPRISED) ? s * 6 / 5 : s) + 16;
  if (my > FACE_Y0 + FACE_H - 8) my = FACE_Y0 + FACE_H - 8;
  switch (kind) {
    case 0: tft.fillCircle(160, my - 8, 12, eye565); tft.fillCircle(160, my - 12, 12, bg565); break;
    case 1: tft.fillCircle(160, my + 8, 12, eye565); tft.fillCircle(160, my + 12, 12, bg565); break;
    case 2: tft.fillCircle(160, my, 7, eye565); tft.fillCircle(160, my, 4, bg565); break;
    default: tft.fillRoundRect(150, my - 2, 20, 4, 2, eye565); break;
  }
}

void drawFace(uint8_t ex) {
  tft.fillRect(0, FACE_Y0, SCR_W, FACE_H, bg565);
  int s = cfg.eyeSize, ext = s * 6 / 5;
  int cy = FACE_CY + cfg.eyeY;
  if (cy - ext < FACE_Y0 + 2) cy = FACE_Y0 + 2 + ext;
  if (cy + ext > FACE_Y0 + FACE_H - 2) cy = FACE_Y0 + FACE_H - 2 - ext;
  int g = cfg.eyeGap / 2;
  drawEye(160 - g, cy, s, ex, true);
  drawEye(160 + g, cy, s, ex, false);
  drawMouth(ex, cy, s);
}

void centerPrint(const char* s, int y, uint8_t size, uint16_t col) {
  tft.setTextSize(size);
  int16_t x1, y1; uint16_t w, h;
  tft.getTextBounds(s, 0, y, &x1, &y1, &w, &h);
  tft.setTextColor(col);
  tft.setCursor((SCR_W - (int)w) / 2, y);
  tft.print(s);
}

// =====================================================================
//  what to show
// =====================================================================
uint8_t baseExpr() {
  switch (state) {
    case ST_IDLE:  return sleeping ? EX_SLEEPY : cfg.idleExpr;
    case ST_READY: return EX_NORMAL;
    case ST_FOCUS: return phoneAway ? cfg.rx[EV_PICKUP].expr : cfg.focusExpr;
    case ST_BREAK: return EX_HAPPY;
  }
  return EX_NORMAL;
}

uint8_t currentExpr() {
  uint8_t e = (tempExpr != 255 && tnow < tempUntil) ? tempExpr : baseExpr();
  bool canBlink = (e != EX_CLOSED && e != EX_SLEEPY && e != EX_LOVE);
  if (canBlink && tnow < blinkUntil) return EX_CLOSED;
  return e;
}

void renderFace() {
  uint8_t e = currentExpr();
  if (e != shownExpr || faceDirty) {
    drawFace(e);
    shownExpr = e; faceDirty = false;
  }
}

void statusText(char* out, size_t n) {
  if (tnow < msgUntil) { strlcpy(out, msgBuf, n); return; }
  if (lowBat && vbat > 0 && vbat < 3300) { strlcpy(out, "Charge me, please!", n); return; }
  switch (state) {
    case ST_IDLE:
      if (wifiOn) strlcpy(out, "Wi-Fi Sprout / sprout123", n);
      else if (sleeping) strlcpy(out, "zzz", n);
      else strlcpy(out, "Put your phone on the dock", n);
      break;
    case ST_READY: strlcpy(out, cfg.tapToStart ? "Tap my head to focus" : "Starting soon...", n); break;
    case ST_FOCUS: strlcpy(out, phoneAway ? "Put your phone back" : "Focusing", n); break;
    case ST_BREAK: strlcpy(out, "Break time", n); break;
  }
}

void renderBars() {
  // top bar
  int sig = (wifiOn ? 1 : 0) | (chargingDetected ? 2 : 0) | (lowBat ? 4 : 0);
  if (sig != shownBarSig || barsDirty) {
    tft.fillRect(0, 0, SCR_W, BAR_H, bg565);
    if (wifiOn) { tft.setTextSize(2); tft.setTextColor(eye565); tft.setCursor(6, 6); tft.print("192.168.4.1"); }
    if (chargingDetected) {
      tft.fillTriangle(302, 3, 290, 15, 299, 15, eye565);
      tft.fillTriangle(297, 12, 306, 12, 294, 24, eye565);
    }
    if (lowBat) {
      uint16_t red = tft.color565(255, 80, 80);
      tft.drawRect(252, 7, 26, 13, red); tft.fillRect(278, 10, 3, 7, red); tft.fillRect(254, 9, 6, 9, red);
    }
    shownBarSig = sig;
  }
  // timer
  char tb[8] = "";
  uint16_t tcol = eye565;
  if (cfg.showTimer) {
    if (state == ST_FOCUS || state == ST_BREAK) {
      long left = (long)(endT - tnow); if (left < 0) left = 0;
      unsigned long secs = (left + 999) / 1000;
      snprintf(tb, sizeof(tb), "%02lu:%02lu", secs / 60, secs % 60);
      if (state == ST_BREAK) tcol = break565;
    } else if (state == ST_READY) {
      snprintf(tb, sizeof(tb), "%02u:00", (unsigned)cfg.focusMin);
      tcol = text565;
    }
  }
  if (strcmp(tb, shownTimer) != 0 || barsDirty) {
    tft.fillRect(0, TIMER_Y - 2, SCR_W, 46, bg565);
    if (tb[0]) centerPrint(tb, TIMER_Y, 5, tcol);
    strlcpy(shownTimer, tb, sizeof(shownTimer));
  }
  // status line
  char st[40]; statusText(st, sizeof(st));
  if (strcmp(st, shownStatus) != 0 || barsDirty) {
    tft.fillRect(0, STATUS_Y - 4, SCR_W, 240 - (STATUS_Y - 4), bg565);
    centerPrint(st, STATUS_Y, 2, text565);
    strlcpy(shownStatus, st, sizeof(shownStatus));
  }
  barsDirty = false;
}

// =====================================================================
//  head movement
// =====================================================================
void addStep(int a, int ms) { if (mqLen < 8) { mq[mqLen].angle = a; mq[mqLen].ms = ms; mqLen++; } }

void startMove(uint8_t mv) {
  mqLen = 0; mqIdx = 0; mqWaiting = false;
  switch (mv) {
    case MV_SHAKE:      addStep(70, 120); addStep(110, 120); addStep(70, 120); addStep(110, 120); addStep(90, 0); break;
    case MV_WIGGLE:     addStep(80, 60); addStep(100, 60); addStep(80, 60); addStep(100, 60); addStep(90, 0); break;
    case MV_TURN_AWAY:  addStep(HEAD_MAX, 1500); break;
    case MV_LOOK_LEFT:  addStep(HEAD_MIN, 1200); addStep(90, 0); break;
    case MV_LOOK_RIGHT: addStep(HEAD_MAX, 1200); addStep(90, 0); break;
    case MV_SWEEP:      addStep(HEAD_MIN, 300); addStep(HEAD_MAX, 300); addStep(90, 0); break;
    default: break;
  }
}

bool moving() { return mqIdx < mqLen; }

void moveUpdate() {
  if (!moving()) { servoTarget = holdAway ? HEAD_MAX : restAngle; return; }
  servoTarget = mq[mqIdx].angle;
  if (servoPos == constrain(servoTarget, HEAD_MIN, HEAD_MAX)) {
    if (!mqWaiting) { mqWaiting = true; mqStepT = tnow; }
    else if (tnow - mqStepT >= mq[mqIdx].ms) { mqIdx++; mqWaiting = false; }
  }
}

void servoUpdate() {
  // Smooth, natural motion: speeds up gently, slows down as it arrives (ease in and out),
  // and writes in microseconds for about 0.1-degree resolution instead of whole-degree hops.
  if (!servoEnabled) { lastServoStep = tnow; return; }
  unsigned long dt = tnow - lastServoStep;
  if (dt < 10) return;
  lastServoStep = tnow;
  if (dt > 60) dt = 60;                                     // after a pause (like a sound), don't jump
  float maxSpeed = 40.0f + 26.0f * constrain((int)cfg.headSpeed, 1, 10);   // 66 to 300 degrees per second
  float accel = maxSpeed * 6.0f;                            // reaches full speed in about 1/6 s
  float t = constrain(servoTarget, HEAD_MIN, HEAD_MAX);
  float err = t - servoPosF;
  float dts = dt / 1000.0f;
  // slow down early enough to stop on target: v^2 = 2 a d
  float stopSpeed = sqrtf(2.0f * accel * fabsf(err));
  float want = (err > 0 ? 1 : -1) * fminf(maxSpeed, stopSpeed);
  if (servoVel < want) servoVel = fminf(want, servoVel + accel * dts);
  else                 servoVel = fmaxf(want, servoVel - accel * dts);
  float next = servoPosF + servoVel * dts;
  bool passed = (err > 0 && next >= t) || (err < 0 && next <= t);   // would cross the target this step
  if (passed || (fabsf(t - next) < 0.3f && fabsf(servoVel) < 20.0f)) { servoPosF = t; servoVel = 0; }
  else servoPosF = next;
  // same 544-2400 us range as neck.write(), so the feedback calibration still matches
  int us = 544 + (int)lroundf(servoPosF * (2400 - 544) / 180.0f);
  if (us != lastServoUs) { neck.writeMicroseconds(us); lastServoUs = us; }
  servoPos = (int)lroundf(servoPosF);
}

void lookAround() {
  if (state != ST_IDLE || sleeping || !cfg.lookAround || moving()) { if (state != ST_IDLE) restAngle = 90; return; }
  if (tnow >= nextLookT) {
    restAngle = 90 + random(-(int)cfg.lookRange, (int)cfg.lookRange + 1);
    nextLookT = tnow + random(5000, 12000);
  }
}

float measuredAngle(int* mvOut) {
  long sum = 0;
  for (int i = 0; i < 8; i++) sum += analogReadMilliVolts(PIN_SERVO_FB);
  int mv = sum / 8;
  if (mvOut) *mvOut = mv;
  return 30 + (mv - FB_MV_30) * 120.0f / (FB_MV_150 - FB_MV_30);
}

void triggerEvent(uint8_t ev);

void boopCheck() {
  if (servoPos != constrain(servoTarget, HEAD_MIN, HEAD_MAX) || moving()) settledT = tnow;
  if (!servoEnabled || tnow - settledT < 700 || tnow < boopCooldown || tnow - boopT < 100) return;
  boopT = tnow;
  int mv; float m = measuredAngle(&mv);
  if (mv < 600 || mv > 2800) { boopHits = 0; return; }   // feedback not connected or out of range
  if (fabs(m - servoPos) > 20) boopHits++; else boopHits = 0;
  if (boopHits >= 3) { boopHits = 0; boopCooldown = tnow + 4000; triggerEvent(EV_BOOP); }
}

// =====================================================================
//  reactions
// =====================================================================
void showReaction(const Reaction& r, unsigned long fallbackMs) {
  unsigned long hold = r.holdMs ? r.holdMs : fallbackMs;
  if (hold) { tempExpr = r.expr; tempUntil = millis() + hold; } else tempExpr = 255;
  tnow = millis();
  renderFace();             // show the face before the sound plays
  playSound(r.sound);
  startMove(r.move);
}

void triggerEvent(uint8_t ev) {
  lastInteraction = millis(); sleeping = false;
  showReaction(cfg.rx[ev], 0);
}

// =====================================================================
//  dock: charging, current, weight, phone
// =====================================================================
void setCharging(bool on) {
  if (on) pinMode(PIN_CHG_OFF, INPUT);                 // released: the dock's pull-up turns charging on
  else  { pinMode(PIN_CHG_OFF, OUTPUT); digitalWrite(PIN_CHG_OFF, LOW); }
  chargingOn = on;
}

void zeroCurrent() {
  setCharging(false); delay(1500);
  long sum = 0;
  for (int i = 0; i < 64; i++) sum += analogReadMilliVolts(PIN_I_SENSE);
  currentOffset = sum / 64;
  setCharging(true);
}

void updateCurrent() {
  if (tnow - currentT < 150) return;
  currentT = tnow;
  long sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(PIN_I_SENSE);
  int mA = max(0, (int)(sum / 16) - currentOffset);
  currentMA = currentMA * 0.7f + mA * 0.3f;
  chargingDetected = chargingOn && currentMA > cfg.chargeMA;
}

void updateScale() {
  // A disconnected or faulty scale gives junk: stuck at 0, -1, or the very top/bottom of the range.
  // Only trust the scale after several believable readings in a row, and drop it after a few junk ones.
  if (scale.is_ready()) {
    long raw = scale.read();
    bool junk = (raw == 0 || raw == -1 || raw >= 8388000 || raw <= -8388000);
    if (junk) { hxGood = 0; if (++hxBad >= 3) { hxOk = false; hxTared = false; hxFirst = true; hxHistN = 0; } }
    else {
      hxBad = 0;
      if (hxGood < 10) hxGood++;
      if (hxGood >= 5) {
        if (!hxTared) { scale.tare(10); hxTared = true; hxFirst = true; }   // newly connected: zero it first
        float g = (raw - scale.get_offset()) / scale.get_scale();
        hxWobble = hxFirst ? 0 : hxWobble * 0.9f + fabs(g - hxPrevG) * 0.1f; hxPrevG = g;
        if (!hxFirst && fabs(g - grams) > 3000) g = grams;              // ignore a single wild spike
        grams = hxFirst ? g : grams * 0.35f + g * 0.65f;
        hxFirst = false; hxOk = true;
      }
      hxLastT = tnow;
    }
  } else if (tnow - hxLastT > 1500) { hxOk = false; hxGood = 0; hxTared = false; hxFirst = true; hxHistN = 0; }

  // slow auto-zero while the tray sits empty and steady
  if (hxOk && state == ST_IDLE && !phonePresent && fabs(grams) < 25) {
    if (fabs(grams - stableG) > 1.0f) { stableG = grams; stableSince = tnow; }
    else if (tnow - stableSince > 30000 && fabs(grams) > 1.5f) {
      scale.tare(5); grams = 0; stableG = 0; stableSince = tnow;
    }
  } else stableSince = tnow;
}

void onPhonePlaced();
void onPhoneRemoved();

float inLo = 0, inHi = 0;   // weight range seen while a phone is being confirmed
void updatePhone() {
  bool in  = hxOk ? (grams >= cfg.phoneMin && grams <= cfg.phoneMax) : chargingDetected;
  bool out = hxOk ? (grams < cfg.phoneMin / 2.0f) : !chargingDetected;
  if (!phonePresent) {
    // A real phone gives a steady weight; an unpowered dock's random noise never holds still.
    if (in) {
      if (!phoneInT || (hxOk && fabs(grams - inLo) > 30) || (hxOk && fabs(grams - inHi) > 30)) { phoneInT = tnow; inLo = inHi = grams; }
      inLo = fminf(inLo, grams); inHi = fmaxf(inHi, grams);
      if (tnow - phoneInT > 400) { phonePresent = true; phoneInT = 0; onPhonePlaced(); }
    } else phoneInT = 0;
  } else {
    if (out) { if (!phoneOutT) phoneOutT = tnow; if (tnow - phoneOutT > 400) { phonePresent = false; phoneOutT = 0; onPhoneRemoved(); } }
    else phoneOutT = 0;
  }
}

void updateCharging() {
  bool want = (cfg.chargeMode == 0) ? true : (cfg.chargeMode == 1) ? (state == ST_FOCUS) : false;
  if (tnow < chargeLockUntil) want = false;
  if (want != chargingOn) setCharging(want);

  // safety: unusually high current for 3 s pauses charging for a minute
  if (currentMA > 2600) {
    if (!highCurrentT) highCurrentT = tnow;
    if (tnow - highCurrentT > 3000) { chargeLockUntil = tnow + 60000; setCharging(false); setMsg("Charging paused", 4000); highCurrentT = 0; }
  } else highCurrentT = 0;

  // phone on the tray but not charging: probably off-center on the coil
  bool shouldCharge = chargingOn && phonePresent && hxOk && (state == ST_READY || (state == ST_FOCUS && !phoneAway));
  if (shouldCharge && !chargingDetected) {
    if (!noChargeT) noChargeT = tnow;
    bool dockPowered = hxOk && hxWobble < 8;   // steady scale = the dock has power
    if (tnow - noChargeT > 20000) { if (dockPowered) setMsg("Center phone on the pad", 4000); noChargeT = tnow; }
  } else noChargeT = 0;
}

void updateBattery() {
  if (tnow - vbatT < 5000 && vbatT != 0) return;
  vbatT = tnow;
  long sum = 0;
  for (int i = 0; i < 8; i++) sum += analogReadMilliVolts(PIN_VBAT);
  vbat = (int)(sum / 8) * 2;
  if (vbat < 2500) { lowBat = false; return; }        // no battery reading (USB only)
  lowBat = vbat < 3450;
  if (vbat < 3300 && servoEnabled) { servoEnabled = false; digitalWrite(PIN_BOOST_EN, LOW); }   // avoid brownouts
  if (vbat > 3500 && !servoEnabled) { servoEnabled = true; digitalWrite(PIN_BOOST_EN, HIGH); }
}

// =====================================================================
//  states
// =====================================================================
void enterState(State s) {
  state = s; stateT = millis();
  restAngle = 90;
  switch (s) {
    case ST_FOCUS:
      endT = stateT + (unsigned long)cfg.focusMin * 60000UL;
      pickups = 0; phoneAway = false; holdAway = false;
      triggerEvent(EV_START);
      break;
    case ST_BREAK:
      endT = stateT + (unsigned long)cfg.breakMin * 60000UL;
      break;
    default: break;
  }
  faceDirty = true;
}

void onPhonePlaced() {
  lastInteraction = tnow; sleeping = false;
  if (state == ST_IDLE) { enterState(ST_READY); triggerEvent(EV_PLACED); }
  else if (state == ST_FOCUS && phoneAway) { phoneAway = false; holdAway = false; triggerEvent(EV_RETURN); }
}

void onPhoneRemoved() {
  if (state == ST_READY) enterState(ST_IDLE);
  else if (state == ST_FOCUS) {
    phoneAway = true; pickups++;
    holdAway = (cfg.rx[EV_PICKUP].move == MV_TURN_AWAY);
    triggerEvent(EV_PICKUP);
  }
}

void updateState() {
  switch (state) {
    case ST_IDLE:
      if (cfg.sleepMin > 0 && !sleeping && (long)(millis() - lastInteraction) > (long)(cfg.sleepMin * 60000UL)) sleeping = true;
      break;
    case ST_READY:
      if (!cfg.tapToStart && (long)(millis() - stateT) > 3000) enterState(ST_FOCUS);
      break;
    case ST_FOCUS:
      if ((long)(tnow - endT) >= 0) {
        phoneAway = false; holdAway = false;
        triggerEvent(EV_DONE);
        char m[40]; snprintf(m, sizeof(m), "Done! Pickups: %d", pickups); setMsg(m, 6000);
        if (cfg.autoBreak) enterState(ST_BREAK);
        else enterState(phonePresent ? ST_READY : ST_IDLE);
      }
      break;
    case ST_BREAK:
      if ((long)(tnow - endT) >= 0) {
        triggerEvent(EV_BREAKDONE);
        setMsg("Break is over!", 4000);
        enterState(phonePresent ? ST_READY : ST_IDLE);
      }
      break;
  }
}

// =====================================================================
//  touch gestures
// =====================================================================
void wifiStart();
void wifiStop();

void onTap() {
  lastInteraction = tnow;
  if (sleeping) { triggerEvent(EV_TAP); return; }
  if (state == ST_READY && cfg.tapToStart) { enterState(ST_FOCUS); return; }
  triggerEvent(EV_TAP);
  if (state == ST_FOCUS) {
    long left = (long)(endT - millis()); if (left < 0) left = 0;
    char m[40]; snprintf(m, sizeof(m), "%ld min to go", (left + 59999) / 60000); setMsg(m, 2500);
  }
}

void onDoubleTap() {
  lastInteraction = tnow;
  if (state == ST_FOCUS) {
    phoneAway = false; holdAway = false;
    setMsg("Session ended", 3000);
    enterState(phonePresent ? ST_READY : ST_IDLE);
  } else if (state == ST_BREAK) {
    setMsg("Break skipped", 3000);
    enterState(phonePresent ? ST_READY : ST_IDLE);
  }
}

void onLongPress() {
  lastInteraction = tnow;
  if (wifiOn) { wifiStop(); setMsg("Wi-Fi off", 2500); }
  else { wifiStart(); setMsg("Wi-Fi Sprout / sprout123", 8000); }
}

void updateTouch() {
  if (tnow - touchT < 20) return;
  touchT = tnow;
  touchVal = touchRead(PIN_TOUCH);
  touchedNow = touchVal < touchBase - cfg.touchDrop;
  if (!touchedNow) touchBase = touchBase * 0.995f + touchVal * 0.005f;   // follow slow drift

  if (touchedNow && !wasTouched) { pressStart = tnow; longFired = false; }
  if (touchedNow && !longFired && tnow - pressStart > 1500) { longFired = true; tapCount = 0; onLongPress(); }
  if (!touchedNow && wasTouched && !longFired && tnow - pressStart > 30) { tapCount++; lastTapT = tnow; }
  if (tapCount > 0 && !touchedNow && tnow - lastTapT > 350) {
    if (tapCount == 1) onTap(); else onDoubleTap();
    tapCount = 0;
  }
  wasTouched = touchedNow;
}

// =====================================================================
//  settings app (Wi-Fi access point + web server)
// =====================================================================
void wifiStart() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);   // plenty for a phone on the same desk, and gentler on the battery
  server.begin();
  wifiOn = true; webLastT = millis(); barsDirty = true;
  playSound(SN_CHIRP);
}

void wifiStop() {
  server.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiOn = false; barsDirty = true;
}

void sendJson(JsonDocument& d) { String s; serializeJson(d, s); server.send(200, "application/json", s); }

void handleRoot() { webLastT = millis(); server.send_P(200, "text/html", INDEX_HTML); }

void handleGetConfig() { webLastT = millis(); JsonDocument d; configToJson(d); sendJson(d); }

void handlePostConfig() {
  webLastT = millis();
  JsonDocument d;
  DeserializationError err = deserializeJson(d, server.arg("plain"));
  if (err) { server.send(400, "application/json", "{\"error\":\"bad json\"}"); return; }
  configFromJson(d);
  applyConfig();
  bool save = server.arg("save") == "1";
  if (save) saveConfig();
  server.send(200, "application/json", save ? "{\"saved\":true}" : "{\"saved\":false}");
}

void handleStatus() {
  webLastT = millis();
  JsonDocument d;
  d["name"] = cfg.name;
  d["state"] = STATE_NAMES[state];
  d["away"] = phoneAway;
  long left = (state == ST_FOCUS || state == ST_BREAK) ? (long)(endT - millis()) / 1000 : 0;
  d["left"] = left < 0 ? 0 : left;
  d["weight"] = hxOk ? roundf(grams * 10) / 10.0f : -1;
  d["current"] = (int)currentMA;
  d["charging"] = chargingDetected;
  d["phone"] = phonePresent;
  d["touch"] = touchVal;
  d["touchBase"] = (int)touchBase;
  d["touched"] = touchedNow;
  d["vbat"] = vbat / 1000.0f;
  d["pickups"] = pickups;
  sendJson(d);
}

void handlePreview() {
  webLastT = millis();
  if (server.hasArg("event")) {
    uint8_t ev = idxOf(EV_NAMES, EV_COUNT, server.arg("event").c_str(), 255);
    if (ev < EV_COUNT) {
      Reaction r = cfg.rx[ev];
      bool savedHold = holdAway; holdAway = false;
      showReaction(r, 2500);
      holdAway = savedHold;
    }
  } else if (server.hasArg("expr")) {
    uint8_t ex = idxOf(EXPR_NAMES, EX_COUNT, server.arg("expr").c_str(), 255);
    if (ex < EX_COUNT) { tempExpr = ex; tempUntil = millis() + 2500; }
  } else if (server.hasArg("sound")) {
    playSound(idxOf(SOUND_NAMES, SN_COUNT, server.arg("sound").c_str(), SN_NONE));
  } else if (server.hasArg("move")) {
    startMove(idxOf(MOVE_NAMES, MV_COUNT, server.arg("move").c_str(), MV_NONE));
  }
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleTare() { webLastT = millis(); if (hxOk) { scale.tare(10); grams = 0; } server.send(200, "application/json", "{\"ok\":true}"); }

void handleReset() {
  setDefaults(); applyConfig(); saveConfig();
  JsonDocument d; configToJson(d); sendJson(d);
}

void handleWifiOff() { server.send(200, "application/json", "{\"ok\":true}"); delay(200); wifiStop(); }

void setupServer() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/config", HTTP_GET, handleGetConfig);
  server.on("/api/config", HTTP_POST, handlePostConfig);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/preview", HTTP_POST, handlePreview);
  server.on("/api/tare", HTTP_POST, handleTare);
  server.on("/api/reset", HTTP_POST, handleReset);
  server.on("/api/wifi_off", HTTP_POST, handleWifiOff);
  server.onNotFound(handleRoot);   // any address opens the app
}

// =====================================================================
//  setup / loop
// =====================================================================
void setup() {
  Serial.begin(115200);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_BOOST_EN, OUTPUT); digitalWrite(PIN_BOOST_EN, LOW);
  setCharging(true);
  randomSeed(esp_random());

  prefs.begin("sprout", false);
  loadConfig();

  // display
  pinMode(PIN_TFT_BL, OUTPUT); digitalWrite(PIN_TFT_BL, HIGH);
  SPI.begin(PIN_TFT_SCK, -1, PIN_TFT_MOSI, PIN_TFT_CS);   // keeps GPIO21 free for DC
  tft.init(240, 320);
  tft.setRotation(1);
  tft.fillScreen(ST77XX_BLACK);   // clear the random startup pixels right away
  tft.setTextColor(0x8410); tft.setTextSize(2);
  tft.setCursor(112, 112); tft.print("waking up");   // shown while the scale zeroes
  pink565 = tft.color565(255, 105, 150);
  tear565 = tft.color565(90, 170, 255);
  break565 = tft.color565(120, 220, 120);

  // dock sensors
  scale.begin(PIN_HX_DT, PIN_HX_SCK);
  pinMode(PIN_HX_DT, INPUT_PULLUP);   // unplugged scale now reads "not ready" instead of random noise
  scale.set_scale(cfg.scaleFactor);
  if (scale.wait_ready_timeout(1500)) { hxOk = true; hxGood = 5; scale.tare(15); hxTared = true; hxLastT = millis(); }
  zeroCurrent();
  applyConfig();

  // touch baseline
  long tsum = 0;
  for (int i = 0; i < 32; i++) { tsum += touchRead(PIN_TOUCH); delay(5); }
  touchBase = tsum / 32.0f;

  // head (same attach settings the feedback was calibrated with)
  neck.attach(PIN_SERVO);
  neck.write(90);
  delay(50);
  digitalWrite(PIN_BOOST_EN, HIGH);

  setupServer();
  lastInteraction = millis();
  nextBlinkT = millis() + 3000;
  enterState(ST_IDLE);
  playSound(SN_HAPPY);
  Serial.println("Sprout is awake");
}

bool dbg = false; unsigned long dbgT = 0;
void loop() {
  tnow = millis();
  while (Serial.available()) { if (Serial.read() == 'd') { dbg = !dbg; Serial.println(dbg ? "debug ON" : "debug OFF"); } }
  if (dbg && tnow - dbgT > 250) {
    dbgT = tnow;
    Serial.printf("t=%5.1fs  weight=%7.1f g  wobble=%5.1f  scaleOK=%d  current=%4d mA  phone=%d  state=%d\n",
                  tnow / 1000.0, grams, hxWobble, hxOk, (int)currentMA, phonePresent, (int)state);
  }

  updateTouch();
  updateScale();
  updateCurrent();
  updateBattery();
  updatePhone();
  updateCharging();
  updateState();

  lookAround();
  moveUpdate();
  servoUpdate();
  boopCheck();

  // blinking
  if (cfg.blinkSec > 0 && tnow >= nextBlinkT) {
    blinkUntil = tnow + 130;
    nextBlinkT = tnow + cfg.blinkSec * 1000UL + random(0, 1500);
  }

  renderFace();
  renderBars();

  if (wifiOn) {
    server.handleClient();
    if ((long)(millis() - webLastT) > 600000L) { wifiStop(); setMsg("Wi-Fi off", 2500); }   // 10 min with no app activity
  }
}