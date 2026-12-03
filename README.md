# Sprout

A desk pet that guards your focus. Put your phone on Sprout's dock, tap its head, and it keeps you company through a focus session. Pick the phone up early and Sprout gets sad and turns away. Put it back and Sprout is happy again.

ECE 1895 final project, University of Pittsburgh. Lia Mironianski.

![Sprout's expressions in each eye shape](docs/faces.png)

## What's in here

| Folder | Contents |
|---|---|
| `firmware/sprout/` | The pet's firmware (Arduino sketch). `web_ui.h` is generated, don't edit it by hand |
| `web/index.html` | The settings app, served by the pet over its own Wi-Fi |
| `tools/embed_ui.py` | Copies the app into the firmware after you change it |
| `tests/` | Bring-up sketches: `pet_test` (display, servo, buzzer, touch), `dock_test` (charging, current, weight), `load_cell_test` (calibration) |
| `hardware/` | OpenSCAD enclosure (`sprout_enclosure_v3.scad`) and the rocker switch bezel |

## How Sprout works

The pet and the dock are joined by an Ethernet cable used as an 8-wire bundle. It is not a network connection, so never plug either end into a router or computer.

- **Phone detection.** A load cell under the dock's tray weighs the phone (main method), and a 0.05 Ω shunt with an INA180 measures the Qi charger's current (confirmation and backup). Weight reacts within a second, and current confirms the phone is actually charging.
- **Charging control.** The pet can switch the dock's Qi charger on and off through a MOSFET. Charging is on by default.
- **The head** turns on a servo with position feedback, so Sprout notices when someone pushes its head.
- **Touch.** Copper foil inside the head is read by the ESP32's capacitive touch input.

### Using it

| Gesture on the head | What it does |
|---|---|
| Tap | Start focus once the phone is on the dock. Otherwise pets Sprout |
| Double tap | End a focus session early, or skip a break |
| Hold 1.5 s | Turn the settings Wi-Fi on or off |

A session goes: **waiting → ready** (phone on the dock) **→ focus** (tap) **→ break → ready**. During focus, lifting the phone triggers the "phone picked up" reaction until it comes back. The pickup count shows when the session ends.

## Settings app

1. Hold Sprout's head for 1.5 seconds. The top of its screen shows `192.168.4.1`.
2. On your phone, join the Wi-Fi network **Sprout** (password `sprout123`).
3. Open **http://192.168.4.1**.

Everything is adjustable from the app: the eye shape, size, spacing, and colors, the mouth, the resting faces, and blinking. Each event gets its own face, sound, and head move. You can also change the focus and break lengths, sounds, head movement, touch sensitivity, the phone's weight range, and charging behavior. Changes show on the pet as you make them, and **Save to pet** stores them in flash. Wi-Fi turns itself off after 10 minutes with the app closed.

The app also works as a preview without the pet: open `web/index.html` in any browser.

## Setup

**Arduino IDE board:** Adafruit Feather ESP32 V2 (esp32 board package by Espressif).

**Libraries** (Library Manager):
- Adafruit ST7789 Library (installs Adafruit GFX)
- ESP32Servo
- HX711 by Bogdan Necula
- ArduinoJson by Benoit Blanchon, version 7

Open `firmware/sprout/sprout.ino` and upload. If you change `web/index.html`, run `python3 tools/embed_ui.py` before uploading.

**Upload tips:** close the Serial Monitor first, and keep the battery plugged in. A laptop USB port alone can't always hold the 3.3 V supply steady.

## Pins (pet board)

| Function | GPIO | Feather label |
|---|---|---|
| Display CS / DC / RST / backlight | 4 / 21 / 20 / 32 | A5 / MI / SCL / 32 |
| Display SCK / MOSI | 5 / 19 | SCK / MO |
| Servo signal / feedback | 25 / 39 | A1 / A3 |
| MiniBoost enable (servo power) | 13 | 13 |
| Buzzer | 26 | A0 |
| Touch pad | 27 | 27 |
| Dock current (I_SENSE) | 34 | A2 |
| HX711 data / clock | 33 / 7 | 33 / RX |
| Charger off (CHG_OFF) | 8 | TX |

The display's DC is on GPIO 21, which the ESP32 normally assigns to SPI, so the firmware calls `SPI.begin(5, -1, 19, 4)` before starting the display.

## Calibration (already in the defaults)

| Value | Default | How it was measured |
|---|---|---|
| Scale factor | 380.87 counts/g | `load_cell_test`, `c 227` with a 227 g phone |
| Servo feedback | 1015 mV at 30°, 2357 mV at 150° | `pet_test` |
| Phone weight range | 150 to 350 g | phone with and without case, plus heat drift while charging |
| Charging threshold | 200 mA | empty pad 25 to 60 mA, phone charging up to about 2.2 A |
| Touch | reading drops 150 below its resting level | bare pin; retest through the head's plastic |

Change any of these in the app's Dock and Moves tabs, or in `setDefaults()` in the firmware.

## Safety notes

- The Qi charger draws about 2.2 A, slightly over its 2 A rating. Use 20 to 22 AWG wire (or doubled thinner wire) for the dock's 5 V and charger connections, and keep the vents clear. The firmware pauses charging if the current stays above 2.6 A.
- The LiPo sits under the pet board. Keep a barrier between the battery and the board's solder joints, and replace the battery if it's ever swollen, punctured, or warm while idle.
