// ESP32-DMX-Deck-XL — presets and DMX channel settings
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 30 presets. Preset 1 is Off (all zero, fixed). Each other preset is a scene or
// a zone: on the deck's page 1, row 1 has Off and the first 7 scenes, row 2 the
// first 8 zones (both in preset order). A tap on a scene plays it alone; a tap on
// a zone adds it to what's playing, or takes it out.
// Presets and the live faders use channels() consecutive DMX channels (1-48, default 16)
// from the "first channel" setting. Each preset stores all 48 levels, so changing the
// number of channels only shows or hides them (hidden channels send 0).
// Recall crossfades from the current levels to the preset over its fade time
// (Fade key: Fast / Normal / Slow). Master scales the whole stage and resets
// to 100% on a preset change.
#pragma once
#include <Arduino.h>
#include "src/webui/auth.h"

namespace presets {

constexpr int COUNT    = 30;          // more than the deck has keys (deck::setKeyPreset puts them on keys); 30 at most (bit masks)
constexpr int CHANNELS = 48;           // most channels (array size); channels() is how many are used
constexpr int CHANNELS_DEFAULT = 16;
constexpr int PRESET_NAME_MAX = 24;      // three lines on a 96 px deck key, when its words fit them
constexpr int CHNAME_MAX = 12;
constexpr uint16_t FADE_DEFAULT = 0xFFFF;   // preset uses the default fade time
// Levels are stored past full (up to 400 %, 1020) so brightening a preset and
// saving it keeps its balance; the output itself stops at 255.
constexpr uint16_t LEVEL_MAX = 1020;
constexpr int MASTER_MAX = 400;             // Brighter can go to 400 %

struct Preset {
  char     name[PRESET_NAME_MAX + 1];
  uint16_t level[CHANNELS];       // 0-1020 (255 = full; more = brighter than full, output capped)
  uint16_t fadeDs;                // tenths of a second, or FADE_DEFAULT
  uint8_t  operatorEdit;          // 1 = operators may edit
};

void begin();

const Preset &get(int n);          // n = 1..COUNT
bool canEdit(int n, auth::Role role);

// Save a preset. operatorEdit < 0 = leave unchanged (operators can't change it).
// Returns "" or a message for the user.
// zone: 1 = zone, 0 = scene, -1 = unchanged (admin only, like operatorEdit).
String save(int n, const String &name, const uint16_t *levels, uint16_t fadeDs,
            int operatorEdit, auth::Role role, int zone = -1);
// Names made from what's on (autoname.h), "" = none to offer. suggestStage: for saving the stage into
// preset n, asked before the save. suggest: for levels and house lights as the web page has them.
String   suggestStage(int n);
String   suggest(int n, const uint16_t *levels, const String &house);
void     makeScene(int n);          // n is unused: it's going to be a scene
String   newName();                 // "New scene", "New scene 2"..: one that isn't taken
bool     anyOn();                   // something is on: a stage light, or a house light that isn't pinned
void     rename(int n, const String &name);   // only the name; undoing the last save still works, and puts the old one back
bool     unused(int n);           // blank, with its default name: free for a new one
String   remove(int n);           // delete it: blank again, out of what's playing (the lights stay as they are)
bool     isZone(int n);           // preset n is a zone (never Off)
uint32_t zones();                 // bit n = preset n is a zone

void recall(int n);               // crossfade to preset n
// Save what's on stage now (master included) into preset n, which must be the
// active one; master goes back to 100 % with no visible change.
void saveFromStage(int n, const char *where);
// Undo: the version of a preset from before its last save (one level).
int    undoPreset();              // 0 = nothing to undo
String undo(auth::Role role, const char *where);
int scaleToFull();                // each preset's brightest channel to 100 % (keeps its balance); returns how many changed
// Deck: holding the just-saved key again within 30 s with nothing changed undoes.
bool   undoByHold(int n);
bool   undoReady(int n);          // holding preset n now would undo (for the key text)
// A live fader on the web page (channel index 0..channels()-1, output level 0-255).
void liveSet(int i, uint8_t v, bool atMaster = false);
void channelToggle(int i);        // a light's own key: on at the master's brightness, or off
bool manual();                    // the stage was changed by hand since the last recall
void stageTouched();              // a light on stage changed (also one no preset sets): holding the key just saved saves again
void markManual();                // a light the playing preset sets was changed by hand (house lights)
bool atMax();                     // Brighter can't go further (every lit channel is at full)
bool grandMaster();               // Lights -/+ stays across presets
void masterReset();               // back to 100 % (both Lights keys together)
int  active();                    // last recalled or added preset (leads a combination), 0 = none
// Combining: several presets at once, each channel at its highest level among them.
void toggle(int n);               // add n to what's playing, or take it out (Off: plays alone)
void checkOff();                  // a light was turned off by hand: if that leaves everything off, Off plays
void zonesOff();                  // take every zone out of what's playing (only zones: Off)
bool anyZonePlaying();
bool lit(int n);                  // its key is lit: playing, or a zone the playing scene was saved with
uint32_t playingZones();          // bit n = zone n lit
uint32_t zonesOf(int n);          // the zones scene n was saved with
void setZonesOf(int n, uint32_t zones);
void revert();                    // drop changes made by hand: what's playing, as saved
bool playing(int n);              // n is part of what's playing
bool blank(int n);                // never saved, or nothing in it: saving into it takes in any house light
void lookChanged();               // a preset's house lights were changed on the deck
void trim(int n, int dir);        // Lights -/+ for playing preset n only (dir -1/+1 by the Lights step; 0 = as saved)
int  trimOf(int n);               // its trim in % (100 = as saved)
bool combined();                  // more than one preset playing
uint32_t combo();                 // bit n = preset n playing
void setActive(int n);            // e.g. a preset saved while previewed on stage
uint32_t version();               // changes whenever a preset or setting is saved

// Master level (0-100 %), stepped by the master step setting.
int  master();
int  masterStepPct();             // Brighter / Dimmer step setting (%)
void masterStep(int dir);         // +1 / -1
// Fade speed: 0 Fast, 1 Normal (preset's own time or default), 2 Slow.
int  fadeMode();
const char *fadeModeName();
void cycleFadeMode();
bool fading();

// Console hand-off. What goes on stage when the console stops sending:
// 0 = hold its last look (default), 1 = preset 1 (Off), 2 = the last preset.
int  handbackMode();
bool held();                      // showing the console's held look (no preset picked since)
int  blinks();                    // deck/web key blinks at hand-back (0-3)

// DMX settings
int    firstChannel();            // presets use firstChannel() .. +channels()-1
int    channels();                // channels in use (1-48)
String channelName(int i);        // i = 0..CHANNELS-1, "" = unnamed
uint16_t defaultFadeDs();
uint16_t fastDs();
uint16_t slowDs();
// count: channels in use (1-48). names: all CHANNELS (callers pass the current ones
// for any they don't change).
String saveSettings(int first, int count, const String names[CHANNELS], uint16_t defaultFadeDs);
// Per-channel maximum output (10-100 %): nothing on that channel goes higher,
// whatever the preset, live fader or Lights + says.
String saveLimits(const uint8_t pct[CHANNELS]);
String limitsJson();
int    maxPct(int i);             // channel i's maximum (%)
// grand: 1 = Lights -/+ stays across presets (grand master), 0 = resets at each, -1 = unchanged.
String saveFadeSettings(uint16_t fastDs, uint16_t slowDs, int masterStep, int grand = -1);
String saveConsoleSettings(int handback, int blinks, int powerOn = -1);

// Power-up: 0 = preset 1 (Off), 1 = the last preset and master (default).
// The last preset is saved on each recall; master 2 s after it stops changing.
int  powerOnMode();
void loop();                      // call from loop(): saves master when it settles

String json(auth::Role role, bool withPresets = true);
bool   jsonPart(auth::Role role, int part, String &out);   // the same in pieces (web.cpp streams it)
String rawJson();                 // stage before the output cap, for "Update from stage"     // preset list for the web page
String settingsJson();            // first channel, names, default fade

}  // namespace presets
