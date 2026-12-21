// ESP32-DMX-Deck-XL — Elgato Stream Deck MK.2 over USB host (ESP32-S3 only)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The deck plugs into the S3's USB-C port (the board's USB is a host then;
// power comes from the shield's 5 V terminal). The 15 keys mirror the
// Presets page, in the same order:
//
//   Preset 1  Preset 2  Preset 3  Preset 4  Preset 5
//   Preset 6  Preset 7  Preset 8  Master-  Master+
//   Deck -   Deck +   Fade     Lock     Status
//
// Key images are drawn on the device (keys.cpp) and sent as JPEGs. All USB
// work runs in its own tasks, so the deck keeps working with Wi-Fi down.
// On boards without USB host (Thing Plus) everything here is a no-op.
#pragma once
#include <Arduino.h>

namespace deck {

void begin();
bool supported();                 // this board can host the deck
bool connected();                 // a deck is plugged in and ready
int  brightness();                // %, saved
void brightnessStep(int dir);     // +1 / -1 (10 % steps, 10 % to the maximum)
int  maxBrightness();             // Settings, default 50 %: the brightest Deck + goes
void setMaxBrightness(int pct);   // lowers the current brightness if it's above
int  keyCorner();                 // Settings: rounded corners on coloured keys (px, default 10)
void setKeyCorner(int px);        // redraws every key

// What each of the 15 keys shows: text ('\n' = line break) and colours.
struct Face {
  char text[28]; uint32_t bg, fg;
  uint8_t fill = 0; uint32_t fillBg = 0;      // deck only: lower part filled (a hold's progress)
  bool operator==(const Face &o) const {
    return bg == o.bg && fg == o.fg && fill == o.fill && fillBg == o.fillBg && !strcmp(text, o.text);
  }
};
Face faceFor(int key, bool web = false);   // web: without the deck-only approval / reset messages
String facesJson();             // all 15, for the web pages
// Preset pages. Page 1: Off + presets 2-10 on the top two rows. Page 2: Off +
// presets 11-17, then Keys -/+. Bottom row on both: Lights -/+, Fade, Lock, More/Back
// (the last key and its web copy switch pages; a waiting sign-in comes first).
int  page();
void togglePage();
int  presetForKey(int k);

// Password reset from the deck (off unless an admin allows it): hold Lock +
// Status while switching the device on, ~13 s in all (the deck is read ~3 s
// after power-up, then 10 s of holding). Saved.
bool resetAllowed();
void setResetAllowed(bool on);

// Lock: hold the deck's Lock key 2 s to lock or unlock (an admin can also
// do it on the Presets page). While locked, preset, Master and Fade keys do
// nothing, on the deck and for operators on the web; Deck -/+ and Status
// still work. Saved, so it survives a restart.
bool locked();
void setLocked(bool on, const char *where);

// Short JSON for the live (websocket) state: {"sup":..,"on":..,"br":..,...}
String json();

}  // namespace deck
