// ESP32-DMX-Deck-XL — house lights: network wall dimmers and switches
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The deck runs a small MQTT broker. Each house light is an ESPHome device
// (e.g. a flashed Feit dimmer) that connects to it with the login set in
// Settings, publishes its state, and takes commands:
//   dimmer: <node>/light/dimmer/state   (JSON)   <node>/light/dimmer/command
//   switch: <node>/switch/switch/state  (ON/OFF) <node>/switch/switch/command
// <node> is the device's ESPHome name; the entities are named "Dimmer" / "Switch".
//
// Presets can set each light: Leave (default), Off, or On (dimmers: at a
// level). Lights −/+ scales the dimmers the active preset turned on.
// Nothing here ever waits on the network: commands are queued and sent from
// loop(), and a light that isn't connected is simply shown as offline.
#pragma once
#include <Arduino.h>
#include "autoname.h"

namespace house {

constexpr int LIGHTS = 16;                 // lights (device slots)
constexpr int LABEL_MAX = 16;
constexpr int NODE_MAX = 31;            // ESPHome names are up to 31 characters
enum Type : uint8_t { None = 0, Dimmer = 1, Switch = 2, Kasa = 3 };   // Kasa: TP-Link switch, node = its IP
enum Mode : uint8_t { Leave = 0, Off = 1, On = 2 };

struct Dev {
  char    name[LABEL_MAX + 1];           // shown on the page
  char    node[NODE_MAX + 1];           // ESPHome device name = MQTT topic prefix (Kasa: IP address)
  uint8_t type;                         // Type; None = free slot
  uint8_t order;                        // position on the page
  uint8_t minLevel;                     // dimmers: level (0-255) the fader's 1 % maps to (lowest steady glow)
};
// What a preset does to each light (by slot). Levels can go past full, as the stage's do: with a
// grand master at 50 %, a dimmer at 80 % is stored as 160 %, so it comes back at 80 %.
constexpr int LOOK_MAX = 1020;
struct Look {
  uint8_t mode[LIGHTS];                    // Mode
  uint16_t level[LIGHTS];                  // dimmers, when On: 1-LOOK_MAX (255 = full)
};

void begin();                           // after net::begin()
void loop();                            // nothing: the broker runs in its own task

bool any();                             // at least one light set up
bool enabled();                         // Settings > House lights > Turned on
// For the Lights page: the lights in page order, and their live state.
String devicesJson();                   // [{"s":slot,"name":..,"node":..,"type":"dimmer"|"switch","min":0-255,"key":0-24[,"demo":true]}, ...]
String stateJson();                     // [[slot,online,on,level], ...] in page order
// Live control from the page: dimmers 0-255 (0 = off), switches 0/1.
void set(int slot, int value);

// House lights on the deck: any key of rows 1-3 but Off (key 1) can be for house lights
// (HOUSE_KEYS_DEFAULT: row 3); the others are presets. Each light is on one key, or on none.
// Lights on the same key work together, named by the words their names start with (e.g.
// "Track Left" and "Track Right" -> "Track"), else "Track Left +1".
constexpr int DECK_KEYS = 24;
constexpr uint32_t HOUSE_KEYS_ALL = 0xFFFFFE, HOUSE_KEYS_DEFAULT = 0xFF0000;   // bit k-1 = key k
bool     isHouseKey(int key);            // key 1-24 is for house lights
uint32_t houseKeys();
void     setHouseKeys(uint32_t keys);    // a key that's no longer one keeps its lights for when it's one again
bool     keyFree(int key);               // no house light is on it
void     swapKeys(int a, int b);         // the lights and the kind of keys a and b (1-24)
String   setKeyLights(int key, const String &slots);   // key is for house lights, these ones ("0,3"; they leave their old key)
struct DeckKey {
  char    name[LABEL_MAX + 5];           // "" = nothing on this key
  bool    dimmers;                       // a dimmer is on it
  bool    online;                        // any of them
  bool    on;                            // any of them
  uint8_t level;                         // dimmers: the highest level (0-255)
  bool    pinned;                        // presets leave it alone
};
DeckKey deckKey(int i);                  // i = 0-23 (key - 1), as in the calls below
void    deckTap(int i);                  // any on -> all off, else all on
void    deckPin(int i);                  // key held: presets leave its light(s) alone, or set them again
void    deckTrim(int i, int dir, int step);   // key held + Lights -/+: its dimmers only, by step % (dir 0: back to as it was)
bool    unpinnedOn();                    // a light that isn't pinned is on
std::vector<autoname::Item> nameLights(int n, bool fresh, uint32_t scenes);   // for presets::suggestStage
bool    asSaved(int n);                  // every light preset n turns on is still on
std::vector<autoname::Item> nameLights(const String &csv);                    // and presets::suggest
bool    anyOn();                         // any house light on
void    nowOff();                        // everything is off and Off is playing: no preset sets these now
void    allOff();                        // every house light off

// Settings (admin)
String configJson(bool withPassword);   // broker on/off, login (password only for backups), devices
// devs: one line per light in page order, "slot|type|node|min,key,demo|name" (slot -1 = new; min 0-255, dimmers;
// deck key 1-24, 0 none, -1 as in an older backup; without one a light keeps its own; demo 1: nothing is sent to it, and node can be empty).
// pass: "" keeps the current one.
String saveConfig(bool on, const String &user, const String &pass, const String &devs, int stepMs = 0,
                  const String &kasaUser = "", const String &kasaPass = "", const String &kasaHash = "");
// kasaUser: TP-Link email (same as saved + no password = unchanged; empty = forget the login)
int    stepMs();                         // time between dimmer updates (fades and fader moves)

// Presets (n = 1..8)
const Look &look(int n);
String lookJson(int n);                 // [[mode,level], ...] by slot
// "mode:level,mode:level,..." by slot
String saveLook(int n, const String &csv);
void   recall(int n, uint16_t fadeDs);   // a preset was recalled (master back to 100 %)
// Presets combined (bit n = preset n): each light On if any has it On (dimmers at
// the highest level), else Off if any has it Off, else left as it is.
void   recallMask(uint32_t mask, uint16_t fadeDs);
// Saving what's playing into preset n: the lights it sets. fresh: n was blank (presets::blank), so
// any light can go in; otherwise the ones n leaves alone stay Leave. Pinned lights never go in.
void   mergeInto(int n, uint32_t mask, bool fresh);
void   keepAll();                        // only zones changed: the lights stay as they are (master back to 100 % without a grand master)
void   masterAfterRecall(int pct, uint16_t fadeDs);      // the grand master, on the lights a recall just set
void   master(int pct);                  // Lights −/+ moved the master
void   activate(int n);                  // preset n is on stage without a recall (saved while previewed)
void   scaleLook(int n, float f);        // preset n's dimmer levels times f (past full too, to LOOK_MAX)
void   captureInto(int n, int pct, bool fresh);      // web save: the house lights as they are now into preset n; the stage stays
void   bake(int n, int pct, bool fresh);             // preset n saved from the stage at master pct
void   forget(int n);                    // preset n is deleted
bool   allLeave(int n);                  // preset n sets no house light
// Deck: a scene's key held and a house light's key tapped: Leave <-> as it is now (Off: Leave <-> off; pct: the
// master baked in, 100 with a grand master). lookKey: what the scene does with that key's lights.
void   deckLook(int n, int i, int pct);
struct LookKey { char name[LABEL_MAX + 5]; uint8_t mode; uint16_t level; };
LookKey lookKey(int n, int i);
void   keepForUndo(int n);
void   undo(int n);

void setUpdating(bool on);          // a firmware update is being received (flash writes stall tasks)

}  // namespace house
