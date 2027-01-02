// ESP32-DMX-Deck-XL — Elgato Stream Deck XL over USB host
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The deck plugs into the board's USB host port: the USB-A socket on the ESP32-P4, the
// USB-C port on the ESP32-S3 (power then comes from the shield's 5 V terminal). It needs
// the P4: over the S3's slower USB it shows no key pictures. 32 keys, 8 x 4, on two pages:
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
// keeps working with Wi-Fi down. On boards without USB host (ESP32)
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
bool suggestNames();              // Settings: offer a name after a save (default on)
void setSuggestNames(bool on);
void setKeyCorner(int px);        // redraws every key

// Background colours of keys that aren't lit (Settings), 0xRRGGBB.
enum KeyColour { COL_SCENE, COL_ZONE, COL_HOUSE, COL_CMD, COL_SCENE_ON, COL_ZONE_ON, COL_HOUSE_ON, COLOURS };
void   setKeyColour(int which, uint32_t rgb, bool save);   // save false: shown only, while choosing
String keyColoursJson(bool defaults);                      // ["#rrggbb", ...] in that order

// What each key shows: text ('\n' = line break) and colours.
struct Face {
  char text[40]; uint32_t bg, fg;
  uint8_t fill = 0; uint32_t fillBg = 0;      // deck only: lower part filled (a hold's progress)
  bool pin = false;                           // a pinned house light: marked
  bool operator==(const Face &o) const {
    return bg == o.bg && fg == o.fg && fill == o.fill && fillBg == o.fillBg && pin == o.pin && !strcmp(text, o.text);
  }
};
Face faceFor(int key, bool web = false);   // web: without the deck-only approval / reset messages
String facesJson();             // all 32, for the web pages
// Page 0 = presets, 1 = each light. The last key switches pages (on the deck and the web).
int  page();
void togglePage();
// Rows 1-3: which preset is on which key (key 1-24; key 1 is Off). n on another key: the two keys change places.
String setKeyPreset(int key, int n);
String setKeyMap(const String &csv);     // all 24 (restore)
String keyMapJson();
void presetRemoved(int n);        // deleted: its key is empty
void saveUndone(int n);           // preset n's last save was undone: a key it was made on is blank again
int  presetForKey(int k);         // the preset on key k on the page shown, 0 = none
int  presetForKey(int k, int page);
void channelTap(int i);           // page 2: DMX channel i (0-based) on at full over what's playing, or off
void housePin(int i);             // house light key i (0-23) held: presets leave its light alone, or set it again
void houseTap(int i);             // house light key i (0-23)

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

// Short JSON for the live (websocket) state: {"sup":..,"on":..,"br":..,...}
String json();

}  // namespace deck
