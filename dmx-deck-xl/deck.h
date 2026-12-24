// ESP32-DMX-Deck-XL — Elgato Stream Deck XL over USB host (ESP32-S3 only)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The deck plugs into the S3's USB-C port (the board's USB is a host then;
// power comes from the shield's 5 V terminal). 32 keys, 8 x 4, on two pages:
//
//   Page 1 (presets)                      Page 2 (lights)
//   Off + the first 7 scenes              DMX channels 1-8
//   the first 8 zones                     DMX channels 9-16
//   house lights                          house lights
//   Lights - Lights + Fade Zones-off      Lights - Lights + Revert Undo-save
//   House-off Lock Status Lights >        Deck - Deck + Status < Presets
//
// The Lights page shows the same keys. Key images are drawn on the device
// (keys.cpp) and sent as JPEGs. All USB work runs in its own tasks, so the deck
// keeps working with Wi-Fi down. On boards without USB host (Thing Plus)
// everything here is a no-op.
#pragma once
#include <Arduino.h>

namespace deck {

constexpr int COLS = 8, ROWS = 4, KEYS = COLS * ROWS;

void begin();
bool supported();                 // this board can host the deck
bool connected();                 // a deck is plugged in and ready
int  brightness();                // %, saved
void brightnessStep(int dir);     // +1 / -1 (10 % steps, 10 % to the maximum)
int  maxBrightness();             // Settings, default 50 %: the brightest Deck + goes
void setMaxBrightness(int pct);   // lowers the current brightness if it's above
int  keyCorner();                 // Settings: rounded corners on coloured keys (px, default 10)
void setKeyCorner(int px);        // redraws every key

// What each key shows: text ('\n' = line break) and colours.
struct Face {
  char text[28]; uint32_t bg, fg;
  uint8_t fill = 0; uint32_t fillBg = 0;      // deck only: lower part filled (a hold's progress)
  bool operator==(const Face &o) const {
    return bg == o.bg && fg == o.fg && fill == o.fill && fillBg == o.fillBg && !strcmp(text, o.text);
  }
};
Face faceFor(int key, bool web = false);   // web: without the deck-only approval / reset messages
String facesJson();             // all 32, for the web pages
// Page 0 = presets, 1 = each light. The last key switches pages (on the deck and the web).
int  page();
void togglePage();
int  presetForKey(int k);         // the preset on key k on the page shown, 0 = none
int  presetForKey(int k, int page);
void channelTap(int i);           // page 2: DMX channel i (0-based) on at full over what's playing, or off
void houseTap(int i);             // house row key i (0-7)

// Password reset from the deck (off unless an admin allows it): hold Lock +
// Status (page 1) while switching the device on, ~13 s in all (the deck is read
// ~3 s after power-up, then 10 s of holding). Saved.
bool resetAllowed();
void setResetAllowed(bool on);

// Lock: hold the deck's Lock key 2 s to lock or unlock (an admin can also
// do it on the Lights page). While locked, preset, light, house, Lights -/+ and
// Fade keys do nothing, on the deck and for operators on the web; Deck -/+,
// Status and the page key still work. Saved, so it survives a restart.
bool locked();
void setLocked(bool on, const char *where);

// Bench tests for the key images (Diagnostics). mode: 0 = 1024-byte reports in 64-byte
// packets, 1 = 1024-byte reports in 512-byte packets (keys by polling), 2 = a complete
// 64-byte report per packet, 3 = over the control channel. sub420: other JPEG type.
// fast: send a packet every 1 ms instead of at the deck's own interval. Saved. Changing to
// or from mode 1, or fast, restarts the board. Returns an error text, empty = done.
String setImageTest(int mode, bool sub420, bool fast);
void   colourTest();              // fills every key with a plain colour for 10 s, no images

// Short JSON for the live (websocket) state: {"sup":..,"on":..,"br":..,...}
String json();

}  // namespace deck
