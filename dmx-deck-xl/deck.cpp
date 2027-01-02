// ESP32-DMX-Deck-XL — Elgato Stream Deck XL over USB host
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Stream Deck XL protocol (Elgato's HID reference; the same commands as the MK.2):
//   input report 0x01:    [01 00 20 00] + 32 key states (1 = pressed),
//                          keys numbered left to right, top to bottom (8 x 4)
//   output report 0x02:   1024 bytes: [02 07 key last lenLo lenHi pageLo pageHi]
//                          + up to 1016 bytes of a 96x96 JPEG, rotated 180°
//   feature 0x03 0x08 n:  brightness n %          feature 0x03 0x02: reset
//   feature 0x06 / 0x05:  serial number / firmware version (read)
//
// Tasks (all on core 0, below Wi-Fi; DMX has core 1 to itself):
//   usb-lib    USB Host Library events
//   usb-client client events: a device arrived or left -> queue
//   deck       opens the deck, reads its keys, draws and sends key images,
//              and acts on presses (same actions as the Presets page)
#include "deck.h"
#include "src/webui/net.h"
#include "src/webui/eth.h"
#include <WiFi.h>
#include <Preferences.h>
#include <atomic>
#include "presets.h"
#include "dmx.h"
#include "src/webui/auth.h"
#include "keys.h"
#include "kbd.h"
#include "house.h"

namespace deck {

static Preferences prefs;
static std::atomic<int>  s_bright{50};
static std::atomic<int>  s_maxBright{50};          // Settings: brightest the Deck + key goes
static std::atomic<bool> s_brightDirty{true};
static std::atomic<bool> s_resetAllowed{false};
static std::atomic<bool> s_locked{false};
static std::atomic<bool> s_lockHolding{false};
static constexpr uint32_t LOCK_HOLD_MS = 2000;      // Lock key held this long: lock / unlock
static std::atomic<uint32_t> s_lockStart{0};        // millis() the Lock key went down
static std::atomic<uint32_t> s_lockedAt{0};         // millis() the deck's Lock key last locked/unlocked
static std::atomic<bool> s_redrawAll{false};
// Preset key held: SAVE_HOLD_MS (3 s) saves the stage (master included) into the preset.
static constexpr uint32_t SAVE_HOLD_MS = 3000;
static constexpr uint32_t HOLD_SHOW_MS = 400;    // "Hold" (and the fill) from here
// House light key: let go within PIN_SHOW_MS = on/off, held PIN_HOLD_MS = pin (or unpin) it.
static constexpr uint32_t PIN_HOLD_MS = 2000, PIN_SHOW_MS = 600;
static std::atomic<int>  s_houseHoldKey{-1};
static std::atomic<uint32_t> s_houseHoldAt{0};
static std::atomic<int>  s_presetHoldKey{-1};       // key being held (its recall waits for release)
static std::atomic<int>  s_trimKey{-1};             // held preset key being trimmed with Lights -/+
// A scene's key held: the house keys show what that scene does with each light, and a tap changes it.
static std::atomic<int>  s_sceneKey{-1};
static std::atomic<uint32_t> s_sceneAt{0};
static std::atomic<int>  s_offKey{-1};              // Off's key, held: it plays when let go, unless the hold set a house light
static std::atomic<bool> s_presetHolding{false};    // held long enough to show "Hold"
static std::atomic<uint32_t> s_holdStart{0};         // millis() the preset key went down
static std::atomic<int>  s_savedKey{-1};
static std::atomic<uint32_t> s_savedAt{0};
static std::atomic<int>  s_undoneKey{-1};
// After a save, the key offers a name made from what's on (on blue that drains) for
// RENAME_MS from when it's let go: a tap takes it; another key, or no tap, keeps the old name.
static constexpr uint32_t RENAME_MS = 3000, SAVED_MS = 1000;   // SAVED_MS: "Saved" first
static std::atomic<bool> s_suggest{true};
static std::atomic<int>  s_renKey{-1};              // the key offering it
static std::atomic<uint32_t> s_renAt{0};            // millis() it starts (0 = the key is still held)
static std::atomic<bool> s_renTap{false};           // that key is down again
static int  s_renPreset = 0;                        // (deck task only)
// A blank key held: what's playing is saved as a new scene, put on that key.
static std::atomic<int>  s_failKey{-1};             // it couldn't be (at s_savedAt)
static std::atomic<bool> s_failDark{false};         // nothing is on; else every preset is used
static std::atomic<int>  s_madeKey{-1};             // the key it was last done on, so undoing it makes the key blank again
static int  s_madePreset = 0, s_madeWas = 0;        // the new preset; what the key had before (s_map)
static bool s_madeHouse = false;                    // it was for house lights
// Naming on the deck: the name key held RENAME_HOLD_MS while it's offering a name opens the keyboard.
static constexpr uint32_t RENAME_HOLD_MS = 1000;
static kbd::Board s_kb;                             // (deck task only)
static_assert(kbd::NAME_MAX_LEN == presets::PRESET_NAME_MAX, "kbd.h: NAME_MAX_LEN");
static int  s_kbKey = 0, s_kbPreset = 0;            // the key and preset it's naming
static char s_renName[presets::PRESET_NAME_MAX + 1] = "";   // written while s_renKey is -1
// Page 1 (presets) or page 2 (each light). Stays on a page until switched.
static std::atomic<int>  s_page{0};

// Settings: the background of keys, inactive and active (command keys only have one). By default scenes are black, zones grey and
// house lights teal, to tell them apart at a glance (the deck shows dark colours darker than a
// monitor does), and the command keys slate.
static constexpr uint32_t COL_DEF[COLOURS] = { 0x000000, 0x464646, 0x0E4E4A, 0x1F2A38,
                                                 0x2ECC71, 0xF0B429, 0xFFF1CC };   // active: green, amber, warm white
static std::atomic<uint32_t> s_col[COLOURS];
static void loadColours() {
  uint32_t c[COLOURS]; memcpy(c, COL_DEF, sizeof(c));
  const size_t len = prefs.getBytesLength("cols");        // v0.16.0-11 and -12 stored the first four only
  if (len && len <= sizeof(c)) prefs.getBytes("cols", c, len);
  for (int i = 0; i < COLOURS; i++) s_col[i] = c[i] & 0xFFFFFF;
}
void setKeyColour(int which, uint32_t rgb, bool save) {
  if (which < 0 || which >= COLOURS) return;
  s_col[which] = rgb & 0xFFFFFF;                 // the keys redraw by themselves
  if (!save) return;
  uint32_t c[COLOURS]; for (int i = 0; i < COLOURS; i++) c[i] = s_col[i];
  prefs.putBytes("cols", c, sizeof(c));
}
String keyColoursJson(bool defaults) {
  String j = "[";
  for (int i = 0; i < COLOURS; i++) {
    char b[16]; snprintf(b, sizeof(b), "%s\"#%06lx\"", i ? "," : "", (unsigned long)(defaults ? COL_DEF[i] : s_col[i].load()));
    j += b;
  }
  return j + "]";
}
// a with pct % of b in it.
static uint32_t mix(uint32_t a, uint32_t b, int pct) {
  uint32_t o = 0;
  for (int s = 0; s < 24; s += 8) o |= (((a >> s & 255) * (100 - pct) + (b >> s & 255) * pct) / 100) << s;
  return o;
}
// Text that reads on bg: black or white, whichever has more contrast (WCAG's formula: equal
// at a luminance of 0.18).
static uint32_t textOn(uint32_t bg) {
  const auto lin = [](uint32_t c) { return powf((c & 255) / 255.0f, 2.2f); };
  return 0.2126f * lin(bg >> 16) + 0.7152f * lin(bg >> 8) + 0.0722f * lin(bg) > 0.18f ? 0x000000 : 0xFFFFFF;
}

static void loadMap();
static void loadBrightness() {
  prefs.begin("deck", false);
  s_maxBright = constrain(prefs.getInt("maxbr", 50), 10, 100);
  s_bright = constrain(prefs.getInt("bright", 50), 10, (int)s_maxBright);
  s_resetAllowed = prefs.getBool("rstok", false);
  s_locked = prefs.getBool("lock", false);
  keys::setCorner(prefs.getInt("corner", 10));
  s_suggest = prefs.getBool("names", true);
  loadColours();
  loadMap();
}

int  keyCorner() { return keys::corner(); }
bool suggestNames() { return s_suggest; }
void setSuggestNames(bool on) { s_suggest = on; prefs.putBool("names", on); }
void setKeyCorner(int px) { keys::setCorner(px); prefs.putInt("corner", keys::corner()); s_redrawAll = true; }

int  page() { return s_page; }
void togglePage() { s_page = s_page ? 0 : 1; }

// ---- layout -----------------------------------------------------------------
// 4 rows of 8. Key k: row k / 8, column k % 8 (left to right, top row first).
//   Page 1  rows 1-2: presets (at first 1 (Off) to 16, 9-16 zones)
//   Page 2  rows 1-2: DMX channels 1-16 (each light on its own key)
//   Both    row 3: house lights, or presets
//           Any key of rows 1-3 but Off can be a preset or house lights (house::isHouseKey).
//           row 4: the command keys below
enum Role : uint8_t { R_NONE, R_PRESET, R_CHANNEL, R_HOUSE,
                      R_LIGHTS_DOWN, R_LIGHTS_UP, R_FADE, R_DECK_DOWN, R_DECK_UP, R_LOCK, R_STATUS, R_PAGE,
                      R_ZONES_OFF, R_HOUSE_OFF, R_REVERT, R_UNDO };
// Row 4. Lights -/+ on the left and Status + the page key on the right of both pages.
static const Role ROW4[2][COLS] = {
  { R_LIGHTS_DOWN, R_LIGHTS_UP, R_FADE, R_ZONES_OFF, R_HOUSE_OFF, R_LOCK, R_STATUS, R_PAGE },
  { R_LIGHTS_DOWN, R_LIGHTS_UP, R_REVERT, R_UNDO, R_DECK_DOWN, R_DECK_UP, R_STATUS, R_PAGE },
};
static int keyOf(int page, Role r) {          // where a row-4 key is on a page, -1 = not there
  for (int c = 0; c < COLS; c++) if (ROW4[page][c] == r) return 3 * COLS + c;
  return -1;
}
static std::atomic<uint32_t> s_addrUntil{0};  // Status key: show the address until then

static Role roleOf(int k, int page) {
  if (k < 0 || k >= KEYS) return R_NONE;
  const int row = k / COLS;
  if (row == 3) return ROW4[page ? 1 : 0][k % COLS];
  if (page && row < 2) return k < presets::channels() ? R_CHANNEL : R_NONE;
  if (house::isHouseKey(k + 1)) return R_HOUSE;
  return presetForKey(k, page) ? R_PRESET : R_NONE;
}
static Role roleOf(int k) { return roleOf(k, s_page); }
// A key of rows 1-3 with nothing on it.
static bool emptyKey(int k) {
  if (k < 1 || k >= 3 * COLS || (s_page && k < 2 * COLS)) return false;
  const Role r = roleOf(k);
  return r == R_NONE || (r == R_HOUSE && house::keyFree(k + 1));
}

// Which preset is on each key of rows 1-3 (0 = none). A key for house lights keeps its preset
// here, unseen, for when it's changed back. Key 1 is always Off.
constexpr int MAP_KEYS = 3 * COLS;
static uint8_t s_map[MAP_KEYS] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24 };
static void saveMap() { prefs.putBytes("kmap", s_map, sizeof(s_map)); presets::lookChanged(); }
static bool goodMap(const uint8_t *m) {       // Off on key 1, nothing twice
  uint32_t seen = 0;
  for (int k = 0; k < MAP_KEYS; k++) {
    if (m[k] > presets::COUNT || (m[k] == 1) != (k == 0) || (m[k] && (seen >> m[k] & 1))) return false;
    seen |= 1u << m[k];
  }
  return true;
}
static void loadMap() {
  uint8_t m[MAP_KEYS];
  if (prefs.getBytesLength("kmap") == sizeof(m) && prefs.getBytes("kmap", m, sizeof(m)) && goodMap(m)) memcpy(s_map, m, sizeof(m));
}
String keyMapJson() {
  String j = "[";
  for (int k = 0; k < MAP_KEYS; k++) { if (k) j += ','; j += String(s_map[k]); }
  return j + "]";
}
String setKeyMap(const String &csv) {
  uint8_t m[MAP_KEYS] = {};
  int from = 0;
  for (int k = 0; k < MAP_KEYS; k++) {
    if (from > (int)csv.length()) return "Bad key list.";
    int c = csv.indexOf(',', from); if (c < 0) c = csv.length();
    m[k] = (uint8_t)csv.substring(from, c).toInt(); from = c + 1;
  }
  if (!goodMap(m)) return "Bad key list.";
  memcpy(s_map, m, sizeof(m)); saveMap();
  return "";
}
String setKeyPreset(int key, int n) {
  if (key < 2 || key > MAP_KEYS || n < 2 || n > presets::COUNT) return "That key can't be changed.";
  int other = 0;
  for (int k = 1; k < MAP_KEYS; k++) if (s_map[k] == n && k != key - 1) other = k + 1;
  if (other && !house::isHouseKey(other)) {   // on another key: the two keys change places
    std::swap(s_map[key - 1], s_map[other - 1]);
    house::swapKeys(key, other);
  } else {                                     // not on a key: what was here stays stored
    if (other) s_map[other - 1] = 0;
    s_map[key - 1] = n;
    house::setHouseKeys(house::houseKeys() & ~(1u << (key - 1)));
  }
  saveMap();
  return "";
}
// What's playing into a new scene on blank key k (0-23), named by what's on.
static void saveNew(int k) {
  s_savedKey = s_undoneKey = s_failKey = -1;
  s_failDark = !presets::anyOn();
  int n = 0;
  if (!s_failDark) {
    if (presets::unused(s_map[k])) n = s_map[k];             // its own, from when it was for house lights
    uint32_t onKeys = 0; for (uint8_t m : s_map) onKeys |= 1u << m;
    for (int pass = 0; pass < 2 && !n; pass++)               // one that isn't on a key, else behind a house light
      for (int m = 2; m <= presets::COUNT && !n; m++) {
        if (!presets::unused(m) || (!pass && (onKeys >> m & 1))) continue;
        bool shown = false;
        for (int j = 1; j < MAP_KEYS; j++) shown |= s_map[j] == m && !house::isHouseKey(j + 1);
        if (!shown) n = m;
      }
  }
  if (!n) { s_failKey = k; return; }
  const int was = s_map[k]; const bool wasHouse = house::isHouseKey(k + 1);
  presets::makeScene(n);
  String nm = s_suggest ? presets::suggestStage(n) : String();
  if (!nm.length()) nm = presets::newName();
  setKeyPreset(k + 1, n);                                    // before the save: changing keys ends a pending undo
  presets::saveFromStage(n, "on the deck (new)");
  presets::rename(n, nm);
  s_madePreset = n; s_madeWas = was; s_madeHouse = wasHouse; s_madeKey = k; s_savedKey = k;
  if (s_suggest) { strlcpy(s_renName, nm.c_str(), sizeof(s_renName)); s_renPreset = n; s_renAt = 0; s_renKey = k; }   // it has it already: to hold for the keyboard
}
// Preset n's last save was undone: if that save made it, its key is blank again.
void saveUndone(int n) {
  const int k = s_madeKey;
  if (k < 0 || n != s_madePreset) return;
  s_madeKey = -1;
  if (!presets::unused(n) || s_map[k] != n) return;
  s_map[k] = s_madeWas;
  if (s_madeHouse) house::setHouseKeys(house::houseKeys() | 1u << k);
  saveMap();
}
void presetRemoved(int n) {
  for (int k = 1; k < MAP_KEYS; k++) if (s_map[k] == n) { s_map[k] = 0; saveMap(); }
}
int presetForKey(int k, int page) {
  return k < 0 || k >= MAP_KEYS || (page && k < 2 * COLS) || house::isHouseKey(k + 1) ? 0 : s_map[k];
}
int presetForKey(int k) { return presetForKey(k, s_page); }

bool locked() { return s_locked; }
void setLocked(bool on, const char *where) {
  if (s_locked == on) return;
  s_locked = on; prefs.putBool("lock", on);
  Serial.printf("[%7.1fs] deck: %s %s\r\n", millis() / 1000.0, on ? "locked" : "unlocked", where);
}

bool resetAllowed() { return s_resetAllowed; }
void setResetAllowed(bool on) { s_resetAllowed = on; prefs.putBool("rstok", on); }

int brightness() { return s_bright; }
int maxBrightness() { return s_maxBright; }
void setMaxBrightness(int pct) {
  s_maxBright = constrain(pct, 10, 100); prefs.putInt("maxbr", s_maxBright);
  if (s_bright > s_maxBright) { s_bright = (int)s_maxBright; s_brightDirty = true; prefs.putInt("bright", s_bright); }
}
// The XL's backlight hardly changes between 50 and 80 of what it's sent (seen on the
// deck, up and down alike), so the shown 10-100 % skips that stretch: ten steps that each
// make a visible difference. 87 and 93 for 80 and 90 % were a jump, then hardly a change.
static uint8_t backlight(int pct) {
  static const uint8_t SEND[] = {10, 17, 23, 30, 37, 43, 50, 83, 90, 100};   // for 10, 20 ... 100 %
  pct = constrain(pct, 10, 100);
  const int i = pct / 10 - 1, part = pct % 10;
  return part ? SEND[i] + (SEND[i + 1] - SEND[i]) * part / 10 : SEND[i];
}
void brightnessStep(int dir) {
  int b = constrain(s_bright + (dir > 0 ? 10 : -10), 10, (int)s_maxBright);
  if (b == s_bright) return;
  s_bright = b; s_brightDirty = true;
  prefs.putInt("bright", b);
}

// Each light on its own key (page 2): on (at the Lights -/+ brightness) over what's playing, or off.
void channelTap(int i) {
  if (i < 0 || i >= presets::channels() || dmx::mode() == dmx::Mode::Console) return;
  presets::channelToggle(i);
}
void houseTap(int i) { house::deckTap(i); }
void housePin(int i) { house::deckPin(i); }

uint32_t s_clearedAt = 0;          // when the deck cleared the passwords (shown on Status)

constexpr uint32_t NAV_BG = 0x2F4A6B;                               // the page key, with the default command colour
constexpr uint32_t OFF_BG = 0x262626, OFF_FG = 0xB8B8B8;           // single lights: off
constexpr uint32_t LIT_BG = 0xF0B429;                               // ... on

static void fmtDs(char *out, size_t n, uint16_t ds) {
  if (ds % 10) snprintf(out, n, "%u.%u s", ds / 10, ds % 10); else snprintf(out, n, "%u s", ds / 10);
}

// A hold's progress, visible round a finger: saving fills the key from the bottom up (green);
// undoing a save just made drains it (orange).
static void holdFace(Face &f, bool un) {
  const uint32_t held = millis() - s_holdStart;
  const float p = constrain((float)((int32_t)held - (int32_t)HOLD_SHOW_MS) / (SAVE_HOLD_MS - HOLD_SHOW_MS), 0.f, 1.f);
  strlcpy(f.text, un ? "Hold\nto undo" : "Hold\nto save", sizeof(f.text));
  f.bg = 0x26303F; f.fg = 0xFFFFFF;
  f.fillBg = un ? 0xC77B12 : 0x1E9E56;
  f.fill = (uint8_t)lroundf((un ? 1.f - p : p) * 255);
  f.fill = f.fill / 16 * 16 + (f.fill ? 15 : 0);   // ~16 steps: smooth enough, fewer redraws
}
static void doneFace(Face &f, bool saved) {
  const uint32_t t = millis() - s_savedAt;
  const bool flash = t < 600 && (t / 100) % 2 == 0;
  strlcpy(f.text, saved ? "Saved" : "Undone", sizeof(f.text));
  f.bg = flash ? (saved ? 0x2ECC71 : 0xF0B030) : (saved ? 0x1E7A46 : 0xB9770E);
  f.fg = flash ? 0x000000 : 0xFFFFFF;
}
// The keyboard, over every key.
static Face kbFace(int k) {
  Face f{}; f.bg = 0x26303F; f.fg = 0xFFFFFF;
  const auto text = [&f](const char *t, uint32_t bg) { strlcpy(f.text, t, sizeof(f.text)); f.bg = bg; };
  switch (s_kb.keyAt(k)) {
    case kbd::K_CHAR: f.text[0] = keys::BIG; f.text[1] = s_kb.mainOf(k); f.text[2] = s_kb.altOf(k); f.text[3] = 0; break;
    case kbd::K_DEL: text("Delete", 0x46566B); break;
    case kbd::K_CANCEL: text("Cancel", 0x7A231A); break;
    case kbd::K_MODE: text(s_kb.digits ? "ABC" : "123", 0x46566B); break;
    case kbd::K_SPACE: text("Space", 0x46566B); break;
    case kbd::K_PLUS: f.text[0] = keys::BIG; f.text[1] = '+'; f.text[2] = 0; f.bg = 0x46566B; break;
    case kbd::K_SUGGEST: text("Suggest", 0x1F6FB5); break;
    case kbd::K_SAVE: text("Save", s_kb.blank() ? 0x1B2A22 : 0x1E7A46); if (s_kb.blank()) f.fg = 0x6F7B74; break;
    case kbd::K_NAME: {                            // as it will look on its key; orange: no more letters fit
      text(s_kb.blank() ? "Name?" : s_kb.name, s_col[presets::isZone(s_kbPreset) ? COL_ZONE : COL_SCENE]);
      if (!s_kb.blank() && s_kb.name[strlen(s_kb.name) - 1] == ' ') strlcat(f.text, "_", sizeof(f.text));
      if (s_kb.full()) f.bg = 0x8A4500;
      f.fg = textOn(f.bg); f.pin = false;
      break;
    }
  }
  return f;
}
Face faceFor(int k, bool web) {
  if (!web && s_kb.open) return kbFace(k);
  Face f{}; f.bg = 0x000000; f.fg = 0xFFFFFF;
  const bool con = dmx::mode() == dmx::Mode::Console;
  const bool lk = s_locked && !web;     // the web page greys these itself, for operators only
  const Role r = roleOf(k);
  if (!web && emptyKey(k)) {
    if (s_presetHolding && s_presetHoldKey == k) holdFace(f, false);
    else if (millis() - s_savedAt < 1500 && s_undoneKey == k) doneFace(f, false);
    else if (millis() - s_savedAt < 1500 && s_failKey == k) { strlcpy(f.text, s_failDark ? "Nothing\nis on" : "No room", sizeof(f.text)); f.bg = 0x9C2A1E; }
    else f.text[0] = 0;
    return f;
  }
  if (r == R_NONE) { f.text[0] = 0; return f; }
  if (r == R_PRESET) {
    const int n = presetForKey(k);
    const bool zone = presets::isZone(n);
    strlcpy(f.text, presets::get(n).name, sizeof(f.text));
    if (!web && s_trimKey == k) {                 // held, Lights -/+ trimming it: its level
      String nm = presets::get(n).name;           // two lines at most, to leave one for the level
      if (nm.length() > 14) { const int sp = nm.lastIndexOf(' ', 14); nm = nm.substring(0, sp > 0 ? sp : 14); }
      snprintf(f.text, sizeof(f.text), "%s\n(%d%%)", nm.c_str(), presets::trimOf(n));
      f.bg = 0x8A4500; f.fg = 0xFFFFFF;
      return f;
    }
    if (!web && s_presetHolding && s_presetHoldKey == k) {
      if (s_renTap && s_renKey == k) {              // on to the keyboard
        const float p = constrain((float)((int32_t)(millis() - s_holdStart) - (int32_t)HOLD_SHOW_MS) / (RENAME_HOLD_MS - HOLD_SHOW_MS), 0.f, 1.f);
        strlcpy(f.text, "Hold\nto type", sizeof(f.text));
        f.bg = 0x26303F; f.fg = 0xFFFFFF; f.fillBg = 0x1F6FB5;
        f.fill = (uint8_t)lroundf(p * 255); f.fill = f.fill / 16 * 16 + (f.fill ? 15 : 0);
      } else holdFace(f, presets::undoReady(n));
      return f;
    }
    // Saved / undone: flash 3 times, then the word for a moment.
    const bool justSaved = s_savedKey == k, justUndone = s_undoneKey == k;
    const uint32_t ra = s_renAt;
    if (!web && s_renKey == k && ra && (int32_t)(millis() - ra) >= 0) {
      // The new name, still, on blue that drains as the time runs out.
      const float left = constrain(1.f - (float)(millis() - ra) / RENAME_MS, 0.f, 1.f);
      strlcpy(f.text, s_renName, sizeof(f.text));
      f.bg = 0x26303F; f.fg = 0xFFFFFF; f.fillBg = 0x1F6FB5;
      f.fill = (uint8_t)lroundf(left * 255);
      f.fill = f.fill / 16 * 16 + (f.fill ? 15 : 0);
      return f;
    }
    if ((justSaved || justUndone) && millis() - s_savedAt < 1500) { doneFace(f, justSaved); return f; }
    f.bg = s_col[zone ? COL_ZONE : COL_SCENE]; f.fg = textOn(f.bg);
    if (con || lk) { f.bg = 0x101010; f.fg = 0x5A5A5A; }
    // Changed by hand since it was recalled: the same purple as "Manual" (holding
    // it saves the changes into it).
    // Off, with a house light on that isn't pinned: something is on, so it isn't green.
    else if (n == 1 && presets::playing(1) && !presets::manual() && house::unpinnedOn()) {}
    else if (presets::playing(n) && presets::manual()) { f.bg = 0x5B3F8C; f.fg = 0xFFFFFF; }
    else if (presets::lit(n)) { f.bg = s_col[zone ? COL_ZONE_ON : COL_SCENE_ON]; f.fg = textOn(f.bg); }   // playing (combined too)
    return f;
  }
  if (r == R_CHANNEL) {
    // Name from Settings (or "Ch 5"); lit while it's on.
    String nm = presets::channelName(k);
    if (nm.isEmpty()) nm = "Ch " + String(k + 1);
    strlcpy(f.text, nm.c_str(), sizeof(f.text));
    const bool on = dmx::get(presets::firstChannel() + k) > 0;
    f.bg = on ? LIT_BG : OFF_BG; f.fg = on ? 0x000000 : OFF_FG;
    if (con || lk) { f.bg = 0x101010; f.fg = 0x5A5A5A; }
    return f;
  }
  if (const int sk = s_sceneKey; r == R_HOUSE && !web && sk >= 0 && millis() - s_sceneAt >= HOLD_SHOW_MS) {
    // "Under\nBalcony\nLeave": two lines of name at most
    const house::LookKey l = house::lookKey(presetForKey(sk), k);
    if (!l.name[0]) { f.text[0] = 0; return f; }
    String nm = l.name;
    if (nm.length() > 14) { const int sp = nm.lastIndexOf(' ', 14); nm = nm.substring(0, sp > 0 ? sp : 14); }
    char st[8];
    if (l.mode == house::On && l.level) snprintf(st, sizeof(st), "%d%%", max(1, (l.level * 100 + 127) / 255));
    else strlcpy(st, l.mode == house::On ? "On" : l.mode == house::Off ? "Off" : "Leave", sizeof(st));
    snprintf(f.text, sizeof(f.text), "%s\n%s", nm.c_str(), st);
    if (l.mode == house::On) { f.bg = s_col[COL_HOUSE_ON]; f.fg = textOn(f.bg); }
    else if (l.mode == house::Off) { f.bg = 0x3A3A3A; f.fg = 0xFFFFFF; }
    else { f.bg = 0x000000; f.fg = 0x8FA3B8; }                     // Leave: no tile
    return f;
  }
  if (r == R_HOUSE) {
    const house::DeckKey h = house::deckKey(k);
    if (!h.name[0]) { f.text[0] = 0; return f; }
    const uint32_t held = millis() - s_houseHoldAt;
    if (!web && s_houseHoldKey == k && held >= PIN_SHOW_MS && held < 60000) {      // the hold's progress, as on a preset key
      const float p = constrain((float)(held - PIN_SHOW_MS) / (PIN_HOLD_MS - PIN_SHOW_MS), 0.f, 1.f);
      strlcpy(f.text, h.pinned ? "Hold\nto unpin" : "Hold\nto pin", sizeof(f.text));
      f.bg = 0x26303F; f.fg = 0xFFFFFF; f.fillBg = 0x1F6FB5;
      f.fill = (uint8_t)lroundf((h.pinned ? 1.f - p : p) * 255);
      f.fill = f.fill / 16 * 16 + (f.fill ? 15 : 0);
      return f;
    }
    f.pin = h.pinned;
    if (h.level) snprintf(f.text, sizeof(f.text), "%s\n%d%%", h.name, max(1, (h.level * 100 + 127) / 255));
    else strlcpy(f.text, h.name, sizeof(f.text));
    if (!h.online) { f.bg = 0x161616; f.fg = 0x5A5A5A; }            // not connected
    else if (h.on) { f.bg = s_col[COL_HOUSE_ON]; f.fg = textOn(f.bg); }
    else { f.bg = s_col[COL_HOUSE]; f.fg = textOn(f.bg); }
    if (lk) { f.bg = 0x101010; f.fg = 0x5A5A5A; }
    return f;
  }
  const uint32_t cmd = s_col[COL_CMD];
  f.bg = cmd; f.fg = textOn(cmd);
  const auto dim = [&f] { f.fg = mix(f.bg, f.fg, 20); };      // nothing for it to do
  switch (r) {
    case R_LIGHTS_DOWN: case R_LIGHTS_UP:
      // "Lights -\n(120%)": what it changes, and (in brackets, so it doesn't read as a
      // target) the brightness now
      if (r == R_LIGHTS_UP && presets::atMax()) strlcpy(f.text, "Lights +\n(max)", sizeof(f.text));
      else snprintf(f.text, sizeof(f.text), "Lights %c\n(%d%%)", r == R_LIGHTS_DOWN ? '-' : '+', presets::master());
      // Grand master: orange, so the keys stand out as the stage's one brightness control.
      if (presets::grandMaster() && !con) { f.bg = 0x8A4500; f.fg = 0xFFFFFF; }
      if (con || lk) dim();
      break;
    case R_DECK_DOWN: case R_DECK_UP:
      // The deck's own backlight: "Deck -\n50%"
      snprintf(f.text, sizeof(f.text), "Deck %c\n%d%%", r == R_DECK_DOWN ? '-' : '+', (int)s_bright);
      break;
    case R_FADE: {
      char t[12];
      const int m = presets::fadeMode();
      if (m == 1) strlcpy(t, "Preset", sizeof(t)); else fmtDs(t, sizeof(t), m == 0 ? presets::fastDs() : presets::slowDs());
      snprintf(f.text, sizeof(f.text), "Fade\n%s", t);
      if (con || lk) dim();
      break;
    }
    case R_LOCK: {
      const uint32_t held = millis() - s_lockStart;
      if (!web && s_lockHolding && held >= HOLD_SHOW_MS) {
        // Like hold-to-save: locking fills the key red from the bottom up,
        // unlocking drains the red away.
        const float p = constrain((float)(held - HOLD_SHOW_MS) / (LOCK_HOLD_MS - HOLD_SHOW_MS), 0.f, 1.f);
        strlcpy(f.text, s_locked ? "Hold to\nunlock" : "Hold\nto lock", sizeof(f.text));
        f.bg = 0x26303F; f.fg = 0xFFFFFF; f.fillBg = 0x9C2A1E;
        f.fill = (uint8_t)lroundf((s_locked ? 1.f - p : p) * 255);
        f.fill = f.fill / 16 * 16 + (f.fill ? 15 : 0);
      } else if (!web && s_lockedAt && millis() - s_lockedAt < 1500) {   // flash 3 times, then the word
        const uint32_t t = millis() - s_lockedAt;
        const bool flash = t < 600 && (t / 100) % 2 == 0;
        strlcpy(f.text, s_locked ? "Locked" : "Lock", sizeof(f.text));   // "Unlocked" is too wide
        if (s_locked) { f.bg = flash ? 0xE74C3C : 0x9C2A1E; f.fg = flash ? 0x000000 : 0xFFFFFF; }
        else if (flash) { f.bg = 0xDDE2E8; f.fg = 0x000000; }
      } else if (s_locked) { strlcpy(f.text, "Locked", sizeof(f.text)); f.bg = 0x9C2A1E; f.fg = 0xFFFFFF; }
      else strlcpy(f.text, "Lock", sizeof(f.text));
      break;
    }
    case R_PAGE:
      strlcpy(f.text, s_page ? "< Presets" : "Lights >", sizeof(f.text));
      f.bg = cmd == COL_DEF[COL_CMD] ? NAV_BG : mix(cmd, f.fg, 20); f.fg = textOn(f.bg);   // stands out a little from the rest
      break;
    // Dimmed when there's nothing for them to do.
    case R_ZONES_OFF:
      strlcpy(f.text, "Zones\noff", sizeof(f.text));
      if (con || lk || !presets::anyZonePlaying()) dim();
      break;
    case R_HOUSE_OFF:
      strlcpy(f.text, "House\noff", sizeof(f.text));
      if (lk || !house::anyOn()) dim();
      break;
    case R_REVERT:
      strlcpy(f.text, "Revert", sizeof(f.text));
      if (con || lk || !presets::manual()) dim();
      break;
    case R_UNDO:
      strlcpy(f.text, "Undo\nsave", sizeof(f.text));
      if (con || lk || !presets::undoPreset()) dim();
      break;
    default: {
      // R_STATUS. Approving and the passwords message are for the person at the deck;
      // the web page keeps showing the usual state on this key.
      const int32_t addrLeft = (int32_t)(s_addrUntil - millis());
      if (!web && s_clearedAt && millis() - s_clearedAt < 4000) { strlcpy(f.text, "Logins\ncleared", sizeof(f.text)); f.bg = 0x8E2B22; f.fg = 0xFFFFFF; }
      else if (!web && auth::approvalPending()) {  // someone is waiting to sign in: flash, press to allow
        strlcpy(f.text, "Auth\nsign-in", sizeof(f.text));
        f.bg = (millis() / 1000) % 2 ? cmd : 0x1E7A46; f.fg = textOn(f.bg);   // green 1 s of every 2 s
      }
      else if (!web && addrLeft > 0) {
        // Pressed: how to reach the web page. With Wi-Fi: the name (3 s), then the IP (3 s);
        // without: the setup hotspot.
        const bool wifi = WiFi.status() == WL_CONNECTED || eth::hasIp();
        if (!wifi) {                                                       // "Hotspot" / "DMX-Deck-XL" / "-8B48"
          const String h = net::hotspotSsid(); const int d = h.lastIndexOf('-');
          if (d > 0) snprintf(f.text, sizeof(f.text), "Hotspot\n%s\n%s", h.substring(0, d).c_str(), h.substring(d).c_str());
          else snprintf(f.text, sizeof(f.text), "Hotspot\n%s", h.c_str());
        } else if (addrLeft > 3000) snprintf(f.text, sizeof(f.text), "%s\n.local", net::hostname().c_str());
        else {
          const String ip = net::ip().toString();
          const int cut = ip.lastIndexOf('.', ip.lastIndexOf('.') - 1);    // "192.168." / "12.206"
          snprintf(f.text, sizeof(f.text), "%s\n%s", ip.substring(0, cut + 1).c_str(), ip.substring(cut + 1).c_str());
        }
      }
      else if (con) { strlcpy(f.text, "Console", sizeof(f.text)); f.bg = 0xB9770E; f.fg = 0xFFFFFF; }
      else if (presets::held()) strlcpy(f.text, "Held", sizeof(f.text));
      else strlcpy(f.text, "Status", sizeof(f.text));
      break;
    }
  }
  return f;
}

static const char *roleCode(Role r) {
  switch (r) {
    case R_PRESET: return "s"; case R_CHANNEL: return "c"; case R_HOUSE: return "h";
    case R_LIGHTS_DOWN: return "m-"; case R_LIGHTS_UP: return "m+"; case R_FADE: return "fade";
    case R_DECK_DOWN: return "b-"; case R_DECK_UP: return "b+"; case R_LOCK: return "lock";
    case R_STATUS: return "st"; case R_PAGE: return "pg";
    case R_ZONES_OFF: return "zo"; case R_HOUSE_OFF: return "ho"; case R_REVERT: return "rv"; case R_UNDO: return "un";
    default: return "";
  }
}

// The faces as JSON for the web pages: [["text","#bg","#fg","role",arg],...], arg =
// the preset (s), channel index (c) or house key (h); a pinned house light has a 6th: 1. The Lights page draws its keys
// from these, so it always matches the deck.
String facesJson() {
  String j = "[";
  char c[48];
  for (int k = 0; k < KEYS; k++) {
    const Face f = faceFor(k, true);
    const Role r = roleOf(k);
    j += k ? ",[\"" : "[\"";
    for (const char *t = f.text; *t; t++) {
      if (*t == '\n') j += "\\n";
      else { if (*t == '"' || *t == '\\') j += '\\'; j += *t; }
    }
    const int arg = r == R_PRESET ? presetForKey(k) : r == R_CHANNEL ? k : r == R_HOUSE ? k : 0;
    snprintf(c, sizeof(c), "\",\"#%06lx\",\"#%06lx\",\"%s\",%d%s]", (unsigned long)f.bg, (unsigned long)f.fg, roleCode(r), arg, f.pin ? ",1" : "");
    j += c;
  }
  return j + "]";
}

}  // namespace deck

#if !CONFIG_IDF_TARGET_ESP32S3 && !CONFIG_IDF_TARGET_ESP32P4

namespace deck {
void begin() { loadBrightness(); }
bool supported() { return false; }
bool connected() { return false; }
String json() { return "{\"sup\":false}"; }
}  // namespace deck

#else

#include "usb/usb_host.h"
#if CONFIG_IDF_TARGET_ESP32S3
#include "soc/usb_dwc_struct.h"
#endif
#include <esp_log.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <mutex>
#include "keys.h"
#include "presets.h"
#include "dmx.h"

namespace deck {

// ---- USB log, shown on the DMX Test page (USB serial is the deck's port now) ----
constexpr int LOG_LINES = 14, LOG_LEN = 96;
static char s_log[LOG_LINES][LOG_LEN];
static int  s_logNext = 0;
static std::atomic<uint32_t> s_logSeq{0};
static portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;

static void logLine(const char *text) {
  char line[LOG_LEN];
  snprintf(line, sizeof(line), "%6.1f %s", millis() / 1000.0, text);
  for (char *c = line; *c; c++) if (*c == '\n' || *c == '\r' || *c == '\033') *c = ' ';
  portENTER_CRITICAL(&logMux);
  memcpy(s_log[s_logNext], line, LOG_LEN);
  s_logNext = (s_logNext + 1) % LOG_LINES;
  portEXIT_CRITICAL(&logMux);
  s_logSeq++;
}

static void logf(const char *fmt, ...) {
  char buf[160];
  va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
  Serial.printf("[%7.1fs] deck: %s\r\n", millis() / 1000.0, buf);
  logLine(buf);
}

// ESP-IDF's own messages (errors only in this build), e.g. the USB host's
// enumeration errors. Copied into the log above, then passed on as usual.
static vprintf_like_t s_prevVprintf = nullptr;
static std::atomic<bool> s_fifoBad{false};      // the USB host refused our buffer sizes
static int idfLog(const char *fmt, va_list ap) {
  char buf[LOG_LEN];
  va_list cp; va_copy(cp, ap);
  vsnprintf(buf, sizeof(buf), fmt, cp);
  va_end(cp);
  // "E (1234) TAG: text" -> "E TAG: text"
  const char *t = buf;
  if (t[0] && t[1] == ' ' && t[2] == '(') { const char *c = strchr(t, ')'); if (c) { static char b2[LOG_LEN]; snprintf(b2, sizeof(b2), "%c%s", t[0], c + 1); t = b2; } }
  if (strlen(t) > 3) logLine(t);
  if (strstr(t, "Invalid FIFO")) s_fifoBad = true;
  return s_prevVprintf ? s_prevVprintf(fmt, ap) : vprintf(fmt, ap);
}

constexpr uint16_t VID = 0x0FD9;
struct Model { uint16_t pid; const char *name; };
static const Model MODELS[] = {
  { 0x006C, "Stream Deck XL" }, { 0x008F, "Stream Deck XL" },     // original (2019) and 2022 models
};
static Face s_sent[KEYS];
static bool s_sentOk[KEYS];
constexpr int IMG_REPORT = 1024, IMG_HEADER = 8, IMG_PAYLOAD = IMG_REPORT - IMG_HEADER;
constexpr int IN_SIZE = 512, IN_MAX = 1024;     // key reports: asked for / the largest packet a deck may use

enum class State : uint8_t { Starting, Waiting, Ready, Other, Error };
static const char *stateName(State s) {
  switch (s) {
    case State::Starting: return "starting";
    case State::Waiting:  return "waiting";
    case State::Ready:    return "ready";
    case State::Other:    return "other";
    default:              return "error";
  }
}

// ---- shared state (shown on the web pages) ---------------------------------
static std::mutex        infoMtx;
static String            s_model, s_serial, s_fw, s_msg, s_pid, s_speed;
static std::atomic<State> s_state{State::Starting};
static std::atomic<uint32_t> s_keysDown{0};
static std::atomic<uint32_t> s_presses{0};
static std::atomic<int>      s_lastKey{-1};
static std::atomic<uint32_t> s_keyMs{0}, s_fullMs{0}, s_errors{0}, s_lastJpg{0};

static void setInfo(State st, const String &msg) {
  std::lock_guard<std::mutex> lk(infoMtx);
  s_state = st; s_msg = msg;
}

// ---- USB --------------------------------------------------------------------
enum class Ev : uint8_t { NewDev, Gone, Key, InErr };
struct Event { Ev ev; uint8_t arg; };
static QueueHandle_t s_events;

static usb_host_client_handle_t s_client = nullptr;
static usb_device_handle_t      s_dev = nullptr;
static uint8_t  s_ifc = 0, s_epIn = 0, s_epOut = 0;
static usb_transfer_t *s_inX = nullptr, *s_outX = nullptr, *s_ctlX = nullptr;
static SemaphoreHandle_t s_outDone, s_ctlDone;
static std::atomic<bool> s_ready{false}, s_inBusy{false}, s_pollKeys{false};
extern uint32_t s_clearedAt;
static TaskHandle_t s_clientTask = nullptr;
static uint32_t s_prevKeys = 0;

static void clientCb(const usb_host_client_event_msg_t *msg, void *) {
  Event e{};
  if (msg->event == USB_HOST_CLIENT_EVENT_NEW_DEV) { e.ev = Ev::NewDev; e.arg = msg->new_dev.address; }
  else if (msg->event == USB_HOST_CLIENT_EVENT_DEV_GONE) { e.ev = Ev::Gone; s_ready = false; }
  else return;
  xQueueSend(s_events, &e, 0);
}

// Called for every device the host enumerates, as soon as its device
// descriptor is read: proof the board sees it, before anything can go wrong later.
static bool enumFilter(const usb_device_desc_t *dd, uint8_t *) {
  logf("USB device %04x:%04x seen (USB %x.%02x, class %d)", dd->idVendor, dd->idProduct,
       dd->bcdUSB >> 8, dd->bcdUSB & 0xFF, dd->bDeviceClass);
  return true;
}

static void libTask(void *) {
  // From here on the USB-C port belongs to the deck, and the USB serial log
  // goes quiet. A short pause lets the start-up messages out first.
  vTaskDelay(pdMS_TO_TICKS(300));
  usb_host_config_t cfg = {};
  cfg.intr_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.enum_filter_cb = enumFilter;
  const bool useDefaults = prefs.getBool("fifobad", false);
#if CONFIG_IDF_TARGET_ESP32P4
  // High-speed USB: images go out in packets of 512 bytes, so sending gets room for two
  // of them: 320 lines of 4 bytes. Control TX 64, RX 480 (key reports, with room to spare).
  // The packet buffer is 1024 lines, less what the hardware keeps for itself.
  const unsigned nptx = 64, ptx = 320, rx = 480;
#else
  // The MK.2 sends its key reports as single 512-byte packets even at full
  // speed, so give most of the USB packet buffer to receiving. The usable
  // size is in a hardware register (on the S3 it's 200 lines of 4 bytes; the
  // rest holds DMA addresses). 256 lines, tried first, was refused.
  // Control TX: 16 lines (one 64-byte packet), periodic TX: 48 (three of the
  // 64-byte image packets), RX: the rest (136 lines = 544 B, room for one
  // 512-byte packet plus its status words).
  unsigned depth = USB_DWC.ghwcfg3_reg.dfifodepth;
  if (depth < 150 || depth > 1024) depth = 200;   // clock may be off before install: use the S3's value
  const unsigned nptx = 16, ptx = 48, rx = depth - 64;
#endif
  if (!useDefaults) {
    cfg.fifo_settings_custom.nptx_fifo_lines = nptx;
    cfg.fifo_settings_custom.ptx_fifo_lines  = ptx;
    cfg.fifo_settings_custom.rx_fifo_lines   = rx;
    logf("starting USB host (buffer lines: RX %u, TX %u + %u)", rx, nptx, ptx);
  } else logf("starting USB host (standard buffers; keys by polling)");
  esp_err_t err = usb_host_install(&cfg);
  if (err != ESP_OK) {
    logf("custom USB buffers refused (%s); using the defaults", esp_err_to_name(err));
    cfg.fifo_settings_custom = {};
    err = usb_host_install(&cfg);
  }
  if (err != ESP_OK) {
    logf("USB host didn't start: %s", esp_err_to_name(err)); setInfo(State::Error, "USB host didn't start (" + String(esp_err_to_name(err)) + ")"); vTaskDelete(nullptr); }
  xTaskNotifyGive(s_clientTask);
  for (;;) {
    uint32_t flags = 0;
    usb_host_lib_handle_events(portMAX_DELAY, &flags);
    if (flags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) usb_host_device_free_all();
  }
}

static void clientTask(void *) {
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);          // wait for usb_host_install()
  usb_host_client_config_t cc = {};
  cc.is_synchronous = false;
  cc.max_num_event_msg = 5;
  cc.async.client_event_callback = clientCb;
  if (usb_host_client_register(&cc, &s_client) != ESP_OK) { setInfo(State::Error, "USB client didn't start"); vTaskDelete(nullptr); }
  setInfo(State::Waiting, "");
  logf("USB host ready; waiting for a device");
  for (;;) usb_host_client_handle_events(s_client, portMAX_DELAY);
}

static void doneCb(usb_transfer_t *x) { xSemaphoreGive((SemaphoreHandle_t)x->context); }

static const char *statusName(int st) {
  static const char *const N[] = { "completed", "error", "timed out", "canceled", "stall", "overflow", "skipped", "no device" };
  return st >= 0 && st < 8 ? N[st] : "?";
}

// Key report [01 00 20 00 k1..k32]: compare with the last one, queue each new press.
static void processKeys(const uint8_t *d, int len) {
  if (len < 4 + KEYS || d[0] != 0x01) return;
  uint32_t now = 0;
  for (int k = 0; k < KEYS; k++) if (d[4 + k]) now |= 1u << k;
  const uint32_t pressed = now & ~s_prevKeys;
  s_prevKeys = now; s_keysDown = now;
  for (int k = 0; k < KEYS; k++) if (pressed & (1u << k)) { Event e{Ev::Key, (uint8_t)k}; xQueueSend(s_events, &e, 0); }
}

static void inCb(usb_transfer_t *x) {
  if (x->status == USB_TRANSFER_STATUS_COMPLETED) processKeys(x->data_buffer, x->actual_num_bytes);
  else if (x->status != USB_TRANSFER_STATUS_NO_DEVICE && x->status != USB_TRANSFER_STATUS_CANCELED) {
    Event e{Ev::InErr, (uint8_t)x->status}; xQueueSend(s_events, &e, 0);   // the deck task switches to polling
    s_inBusy = false;
    return;
  }
  if (s_ready && x->status == USB_TRANSFER_STATUS_COMPLETED && usb_host_transfer_submit(x) == ESP_OK) return;
  s_inBusy = false;
}

// After an error an endpoint stays halted: clear it so it can be used again.
static void recoverEp(uint8_t ep) {
  if (!s_dev || !ep) return;
  usb_host_endpoint_halt(s_dev, ep);
  usb_host_endpoint_flush(s_dev, ep);
  usb_host_endpoint_clear(s_dev, ep);
}

static bool control(uint8_t reqType, uint8_t req, uint16_t value, uint8_t *data, uint16_t len) {
  usb_setup_packet_t *sp = (usb_setup_packet_t *)s_ctlX->data_buffer;
  sp->bmRequestType = reqType; sp->bRequest = req; sp->wValue = value; sp->wIndex = s_ifc; sp->wLength = len;
  const bool in = reqType & 0x80;
  if (!in) memcpy(s_ctlX->data_buffer + sizeof(usb_setup_packet_t), data, len);
  s_ctlX->num_bytes = sizeof(usb_setup_packet_t) + len;
  s_ctlX->device_handle = s_dev; s_ctlX->bEndpointAddress = 0;
  s_ctlX->callback = doneCb; s_ctlX->context = s_ctlDone; s_ctlX->timeout_ms = 1000;
  if (usb_host_transfer_submit_control(s_client, s_ctlX) != ESP_OK) return false;
  if (xSemaphoreTake(s_ctlDone, pdMS_TO_TICKS(1000)) != pdTRUE) return false;   // (not freed: one buffer, reused)
  if (s_ctlX->status != USB_TRANSFER_STATUS_COMPLETED) return false;
  if (in) {
    const int got = s_ctlX->actual_num_bytes - (int)sizeof(usb_setup_packet_t);
    memset(data, 0, len);
    if (got > 0) memcpy(data, s_ctlX->data_buffer + sizeof(usb_setup_packet_t), got < len ? got : len);
  }
  return true;
}
// HID class requests. Report type 3 = feature, 2 = output.
static bool setFeature(uint8_t *d, uint16_t len) { return control(0x21, 0x09, 0x0300 | d[0], d, len); }
static bool getFeature(uint8_t id, uint8_t *d, uint16_t len) { d[0] = id; return control(0xA1, 0x01, 0x0300 | id, d, len); }

static bool sendReport(const uint8_t *buf, int len) {
  if (!s_epOut) return control(0x21, 0x09, 0x0200 | buf[0], (uint8_t *)buf, len);   // no OUT endpoint: SET_REPORT
  memcpy(s_outX->data_buffer, buf, len);
  s_outX->num_bytes = len;
  s_outX->device_handle = s_dev; s_outX->bEndpointAddress = s_epOut;
  s_outX->callback = doneCb; s_outX->context = s_outDone; s_outX->timeout_ms = 1000;
  if (usb_host_transfer_submit(s_outX) != ESP_OK) { recoverEp(s_epOut); return false; }
  static uint32_t logged = 0;
  if (xSemaphoreTake(s_outDone, pdMS_TO_TICKS(1000)) != pdTRUE) {
    if (logged++ < 5) logf("key image: no answer from the deck in 1 s");
    recoverEp(s_epOut);                       // cancels the stuck transfer (its callback runs)
    xSemaphoreTake(s_outDone, pdMS_TO_TICKS(100));
    return false;
  }
  if (s_outX->status != USB_TRANSFER_STATUS_COMPLETED) {
    if (logged++ < 5) logf("key image: %s", statusName(s_outX->status));
    recoverEp(s_epOut);
    return false;
  }
  return true;
}

static String reportString(const uint8_t *p, int len) {
  String s;
  for (int i = 0; i < len && p[i]; i++) if (p[i] >= 32 && p[i] < 127) s += (char)p[i];
  return s;
}

static void closeDevice() {
  s_ready = false; s_offKey = -1; s_kb.open = false;
  if (!s_dev) return;
  for (uint8_t ep : { s_epIn, s_epOut }) {
    if (!ep) continue;
    usb_host_endpoint_halt(s_dev, ep);
    usb_host_endpoint_flush(s_dev, ep);
    usb_host_endpoint_clear(s_dev, ep);
  }
  for (int i = 0; i < 50 && s_inBusy; i++) vTaskDelay(pdMS_TO_TICKS(10));
  usb_host_interface_release(s_client, s_dev, s_ifc);
  usb_host_device_close(s_client, s_dev);
  s_dev = nullptr; s_epIn = s_epOut = 0;
  s_keysDown = 0; s_prevKeys = 0;
}

// A device arrived: open it if it's a deck, find its HID endpoints, claim it.
static bool openDevice(uint8_t addr) {
  if (s_dev) return false;                                  // one deck at a time
  if (usb_host_device_open(s_client, addr, &s_dev) != ESP_OK) { s_dev = nullptr; return false; }
  const usb_device_desc_t *dd;
  usb_host_get_device_descriptor(s_dev, &dd);
  char pid[8]; snprintf(pid, sizeof(pid), "%04x", dd->idProduct);
  const Model *m = nullptr;
  if (dd->idVendor == VID) for (const Model &x : MODELS) if (x.pid == dd->idProduct) m = &x;
  if (!m) {
    char v[40]; snprintf(v, sizeof(v), "USB device %04x:%04x", dd->idVendor, dd->idProduct);
    logf("%s is not a Stream Deck XL; ignoring it", v);
    setInfo(State::Other, String(v) + " isn't a Stream Deck XL");
    usb_host_device_close(s_client, s_dev); s_dev = nullptr;
    return false;
  }
  usb_device_info_t di = {};
  usb_host_device_info(s_dev, &di);
  const bool highSpeed = di.speed == USB_SPEED_HIGH;
  const usb_config_desc_t *cd;
  usb_host_get_active_config_descriptor(s_dev, &cd);
  const usb_intf_desc_t *intf = nullptr;
  for (uint8_t i = 0; i < cd->bNumInterfaces && !intf; i++) {
    int off = 0;
    const usb_intf_desc_t *d = usb_parse_interface_descriptor(cd, i, 0, &off);
    if (d && d->bInterfaceClass == 0x03) intf = d;          // HID
  }
  if (!intf) { setInfo(State::Error, "Deck found, but no HID interface"); usb_host_device_close(s_client, s_dev); s_dev = nullptr; return false; }
  s_ifc = intf->bInterfaceNumber;
  const usb_ep_desc_t *inEp = nullptr;
  for (int i = 0; i < intf->bNumEndpoints; i++) {
    int off = 0;
    const usb_ep_desc_t *ep = usb_parse_endpoint_descriptor_by_index(intf, i, cd->wTotalLength, &off);
    if (!ep || (ep->bmAttributes & 0x03) != 0x03) continue;  // interrupt endpoints only
    // At high speed (ESP32-P4) both endpoints are used as the deck describes them.
    // At full speed the limit is 64 bytes, but the decks still describe 512 or 1024;
    // the host library refuses that for sending. Linux fixes this the same way:
    // treat it as 64. The descriptor is the library's copy in RAM.
    // The XL then shows no pictures, but its keys, brightness and colours work. IN (keys) is
    // kept as described: the deck really sends 512-byte packets, and a 64-byte limit
    // made the first key report an error that stopped the port.
    const bool isIn = ep->bEndpointAddress & 0x80;
    if (!highSpeed && !isIn && (ep->wMaxPacketSize & 0x7FF) > 64) {
      logf("endpoint 0x%02x says %d-byte packets; using 64 (full speed)", ep->bEndpointAddress, ep->wMaxPacketSize & 0x7FF);
      ((usb_ep_desc_t *)ep)->wMaxPacketSize = 64;
    }
    if (isIn) { s_epIn = ep->bEndpointAddress; inEp = ep; } else s_epOut = ep->bEndpointAddress;
  }
  s_pollKeys = false;
  esp_err_t ce = s_epIn ? usb_host_interface_claim(s_client, s_dev, s_ifc, 0) : ESP_ERR_NOT_FOUND;
  if (ce != ESP_OK && inEp && (inEp->wMaxPacketSize & 0x7FF) > 64) {
    // The USB buffers can't take the 512-byte key reports: open the interface
    // anyway (for the images) and ask for the keys over the control channel.
    logf("keys endpoint refused (%s); reading keys by polling instead", esp_err_to_name(ce));
    ((usb_ep_desc_t *)inEp)->wMaxPacketSize = 64;
    s_pollKeys = true;
    ce = usb_host_interface_claim(s_client, s_dev, s_ifc, 0);
  }
  if (ce != ESP_OK) {
    logf("couldn't claim interface %d: %s", s_ifc, esp_err_to_name(ce));
    setInfo(State::Error, "Couldn't claim the deck's interface");
    usb_host_device_close(s_client, s_dev); s_dev = nullptr; s_epIn = s_epOut = 0;
    return false;
  }
  { std::lock_guard<std::mutex> lk(infoMtx); s_model = m->name; s_pid = pid; s_speed = highSpeed ? "high" : "full"; s_serial = ""; s_fw = ""; }
  logf("%s (pid %s), %s-speed USB, interface %d, IN 0x%02x (%d B), OUT 0x%02x", m->name, pid, highSpeed ? "high" : "full",
       s_ifc, s_epIn, inEp ? inEp->wMaxPacketSize & 0x7FF : 0, s_epOut);
  if (!highSpeed) logf("no key pictures at this USB speed: the XL needs a high-speed port (ESP32-P4)");

  uint8_t buf[32];                   // (no deck reset: every key is drawn right away anyway)
  String serial, fw;
  memset(buf, 0, sizeof(buf)); if (getFeature(0x06, buf, 32)) serial = reportString(buf + 2, 30);
  memset(buf, 0, sizeof(buf)); if (getFeature(0x05, buf, 32)) fw = reportString(buf + 6, 26);
  { std::lock_guard<std::mutex> lk(infoMtx); s_serial = serial; s_fw = fw; }
  logf("serial %s, firmware %s", serial.c_str(), fw.c_str());
  // Keys already held when the deck appears (e.g. held while powering up)
  // send no report until they change, so ask for the current state once.
  { uint8_t r[64] = {}; if (control(0xA1, 0x01, 0x0100 | 0x01, r, sizeof(r))) processKeys(r, sizeof(r)); }

  s_ready = true; s_brightDirty = true;
  // A read must be a whole number of packets, and hold the largest one the deck sends.
  const int mps = inEp ? inEp->wMaxPacketSize & 0x7FF : 64;
  s_inX->num_bytes = min((IN_SIZE + mps - 1) / mps * mps, IN_MAX);
  s_inX->device_handle = s_dev; s_inX->bEndpointAddress = s_epIn;
  s_inX->callback = inCb; s_inX->context = nullptr; s_inX->timeout_ms = 0;
  if (!s_pollKeys) {
    s_inBusy = usb_host_transfer_submit(s_inX) == ESP_OK;
    if (!s_inBusy) { logf("couldn't start reading the keys; polling instead"); s_pollKeys = true; }
  }
  setInfo(State::Ready, "");
  return true;
}

// ---- key faces ----------------------------------------------------------------

static uint8_t s_jpg[8192];
static uint8_t s_rep[IMG_REPORT];

static bool sendKey(int key, const Face &f) {
  const uint32_t t0 = millis();
  const size_t len = keys::draw(f.text, f.bg, f.fg, true, s_jpg, sizeof(s_jpg), nullptr, f.fill, f.fillBg, f.pin);
  if (!len) return false;
  s_lastJpg = len;
  for (size_t sent = 0, page = 0; sent < len; page++) {
    const size_t chunk = min(len - sent, (size_t)IMG_PAYLOAD);
    const bool last = sent + chunk == len;
    s_rep[0] = 0x02; s_rep[1] = 0x07; s_rep[2] = key; s_rep[3] = last;
    s_rep[4] = chunk & 0xFF; s_rep[5] = chunk >> 8; s_rep[6] = page & 0xFF; s_rep[7] = page >> 8;
    memcpy(s_rep + IMG_HEADER, s_jpg + sent, chunk);
    memset(s_rep + IMG_HEADER + chunk, 0, IMG_PAYLOAD - chunk);
    if (!sendReport(s_rep, IMG_REPORT)) return false;
    sent += chunk;
  }
  s_keyMs = millis() - t0;
  return true;
}

// ---- the deck task ------------------------------------------------------------
static void kbDone(kbd::Act a) {
  if (a != kbd::Act::Save) return;
  if (!s_locked && presetForKey(s_kbKey) == s_kbPreset) presets::rename(s_kbPreset, s_kb.name);   // (unless it was moved on the web page)
}
static void onKey(int k) {
  s_presses++; s_lastKey = k;
  if (s_kb.open) { kbDone(s_kb.press(k, millis())); return; }
  const bool con = dmx::mode() == dmx::Mode::Console;
  const Role r = roleOf(k);
  if (s_renKey >= 0) { if (s_renKey == k && s_renAt) s_renTap = true; else s_renKey = -1; }   // another key: the old name stays
  if (s_locked && !(r == R_DECK_DOWN || r == R_DECK_UP || r == R_STATUS || r == R_PAGE || r == R_LOCK)) return;   // locked
  if (r == R_PRESET) {
    const int n = presetForKey(k);
    // Another preset key held down (not Off): it works as Shift, and this one is
    // added to what's playing, or taken out if it's in. The held key then neither
    // saves nor recalls when let go.
    if (s_offKey >= 0 && n >= 2) { s_offKey = -1; s_sceneKey = -1; presets::recall(1); }   // Off held, another one pressed: Off first
    if (!con && n >= 2) {
      for (int j = 0; j < KEYS; j++) {
        if (j == k || !(s_keysDown & (1u << j)) || roleOf(j) != R_PRESET || presetForKey(j) < 2) continue;
        if (s_presetHoldKey == j) { s_presetHoldKey = -1; s_presetHolding = false; }
        s_sceneKey = -1;
        if (!presets::lit(presetForKey(j))) presets::recall(presetForKey(j));
        presets::toggle(n);
        return;
      }
    }
    // Any preset but Off: wait for release. A tap plays a scene alone, or adds a zone
    // to what's playing (takes it out if it's in); held 3 s saves what's playing into
    // it; let go in between = nothing. Off plays when let go, however long it was held.
    if (!con && n >= 2) {
      if (!presets::isZone(n)) { s_sceneAt = millis(); s_sceneKey = k; }
      s_presetHoldKey = k; return;
    }
    if (!con && n == 1) { s_sceneAt = millis(); s_sceneKey = k; s_offKey = k; }   // plays when let go; held: what Off does with each house light
  }
  else if (r == R_CHANNEL) channelTap(k);
  else if (const int sk = s_sceneKey; r == R_HOUSE && !con && sk >= 0 && (s_keysDown & (1u << sk))) {
    // A scene's key held: Leave <-> as the light is now (Off's key: Leave <-> off), in that scene only. Its key then
    // neither saves nor plays; the lights themselves don't change.
    if (s_presetHoldKey == sk) { s_presetHoldKey = -1; s_presetHolding = false; }
    if (s_offKey == sk) s_offKey = -1;
    s_sceneAt = millis() - HOLD_SHOW_MS;                       // show it at once
    house::deckLook(presetForKey(sk), k, presets::grandMaster() ? 100 : presets::master());
    presets::lookChanged();
  }
  else if (emptyKey(k)) {                                      // blank: held 3 s saves what's playing as a new scene here
    if (!con && !(s_presetHoldKey >= 0 && (s_keysDown & (1u << s_presetHoldKey)))) s_presetHoldKey = k;
  }
  else if (r == R_HOUSE) {                                     // on/off when let go; held: pin (deck task)
    const int was = s_houseHoldKey;
    if (was >= 0) houseTap(was);                        // two at once: the first one is a tap
    s_houseHoldAt = millis(); s_houseHoldKey = k;
  }
  else if (r == R_LIGHTS_DOWN || r == R_LIGHTS_UP) {
    const int other = keyOf(s_page, r == R_LIGHTS_DOWN ? R_LIGHTS_UP : R_LIGHTS_DOWN);
    // A zone's or the house dimmers' key held down: Lights -/+ changes that one only (both
    // together: back to as it was), if it's lit. With a scene's or a switch's key held they do
    // nothing. The held key then neither saves, pins, recalls nor switches.
    int held = -1;
    for (int j = 0; j < KEYS && !con && held < 0; j++)
      if ((s_keysDown & (1u << j)) && ((roleOf(j) == R_PRESET && presetForKey(j) >= 2) || roleOf(j) == R_HOUSE)) held = j;
    if (held >= 0) {
      const int dir = other >= 0 && (s_keysDown & (1u << other)) ? 0 : r == R_LIGHTS_UP ? 1 : -1;
      if (s_presetHoldKey == held) { s_presetHoldKey = -1; s_presetHolding = false; }
      if (s_houseHoldKey == held) s_houseHoldKey = -1;
      if (roleOf(held) == R_HOUSE) house::deckTrim(held, dir, presets::masterStepPct());
      else if (const int n = presetForKey(held); presets::isZone(n) && presets::lit(n)) { s_trimKey = held; presets::trim(n, dir); }
    }
    else if (con) {}
    else if (other >= 0 && (s_keysDown & (1u << other))) presets::masterReset();   // both together: 100 %
    else presets::masterStep(r == R_LIGHTS_UP ? 1 : -1);
  }
  else if (r == R_DECK_DOWN || r == R_DECK_UP) brightnessStep(r == R_DECK_UP ? 1 : -1);
  else if (r == R_FADE) { if (!con) presets::cycleFadeMode(); }
  else if (r == R_STATUS) {                                  // allow a waiting sign-in, else show the address
    if (auth::approvalPending()) auth::approve("on the deck");
    else s_addrUntil = millis() + 6000;
  }
  else if (r == R_PAGE) { s_presetHoldKey = -1; s_presetHolding = false; s_sceneKey = -1; togglePage(); }   // a held key isn't that preset on the other page
  else if (r == R_ZONES_OFF) { if (!con) presets::zonesOff(); }
  else if (r == R_HOUSE_OFF) house::allOff();
  else if (r == R_REVERT) { if (!con) presets::revert(); }
  else if (r == R_UNDO) { if (const int n = presets::undoPreset(); !con && n && presets::undo(auth::Role::Admin, "on the deck (Undo save)").isEmpty()) saveUndone(n); }
  // Lock: held 2 s, see the deck task
}

static void deckTask(void *) {
  uint32_t lastHb = dmx::handbacks();
  int blinkPhase = -1;                 // -1 = not blinking; even = dark, odd = normal
  constexpr uint32_t BLINK_MS = 200;
  uint32_t phaseAt = 0;
  bool full = false;                   // first complete draw after connecting, for timing
  uint32_t fullT0 = 0;
  uint32_t infoAt = 0; int lastDevs = -1;
  for (;;) {
    if (s_fifoBad.exchange(false) && !prefs.getBool("fifobad", false)) {
      // Can't resize the buffers while running: remember, restart once with the
      // standard sizes (keys then come by polling). DMX stays safe (EN hold).
      prefs.putBool("fifobad", true);
      logf("USB buffer sizes refused; restarting with the standard ones");
      vTaskDelay(pdMS_TO_TICKS(1500));
      ESP.restart();
    }
    if (millis() - infoAt >= 2000 && s_client) {
      infoAt = millis();
      usb_host_lib_info_t li;
      if (usb_host_lib_info(&li) == ESP_OK && li.num_devices != lastDevs) {
        lastDevs = li.num_devices;
        logf("USB devices on the port: %d", li.num_devices);
      }
    }
    Event e;
    if (xQueueReceive(s_events, &e, pdMS_TO_TICKS(20)) == pdTRUE) {
      if (e.ev == Ev::NewDev) {
        logf("new device on address %d", e.arg);
        if (openDevice(e.arg)) { for (bool &ok : s_sentOk) ok = false; full = true; fullT0 = millis(); }
      } else if (e.ev == Ev::Gone) {
        if (s_dev) { logf("deck unplugged"); closeDevice(); }
        setInfo(State::Waiting, "");
      } else if (e.ev == Ev::Key && s_ready) onKey(e.arg);
      else if (e.ev == Ev::InErr && s_ready) {
        logf("reading keys failed (%s); polling for keys instead", statusName(e.arg));
        recoverEp(s_epIn);
        s_pollKeys = true;
      }
      continue;                         // drain events (presses) first
    }
    if (!s_ready) continue;
    if (s_redrawAll.exchange(false)) for (bool &ok : s_sentOk) ok = false;

    // Forgot the admin password, and the board's BOOT button is inside the
    // enclosure: if an admin allowed it, Lock + Status held from power-up
    // (a hold starting in the first 20 s) for 10 s clears the passwords.
    static uint32_t comboAt = 0;
    const int lockK = keyOf(s_page, R_LOCK), statusK = keyOf(s_page, R_STATUS);
    const uint32_t COMBO = lockK >= 0 && statusK >= 0 ? (1u << lockK) | (1u << statusK) : 0;
    if (s_kb.open) { if (s_locked) s_kb.open = false; else kbDone(s_kb.poll(s_keysDown, millis())); }
    if (s_resetAllowed && !s_kb.open && COMBO && (s_keysDown & COMBO) == COMBO) {
      if (!comboAt) comboAt = millis() < 20000 ? millis() : 1;   // too late after power-up: never
      else if (comboAt != 1 && millis() - comboAt >= 10000) {
        auth::clearPasswords("on the deck (Lock + Status held at power-up)");
        s_clearedAt = millis(); comboAt = 1;           // once per hold
      }
    } else comboAt = 0;

    // Lock key held 2 s: lock / unlock (not with Status: that's the reset hold).
    static uint32_t lockAt = 0;
    static bool lockDone = false;
    const bool lockDown = !s_kb.open && lockK >= 0 && (s_keysDown & (1u << lockK));              // Lock is on page 1
    const bool statusDown = statusK >= 0 && (s_keysDown & (1u << statusK));
    if (lockDown && !statusDown) {
      if (!lockAt) { lockAt = millis(); lockDone = false; s_lockStart = lockAt; }
      else if (!lockDone && millis() - lockAt >= LOCK_HOLD_MS) {
        setLocked(!s_locked, "on the deck"); lockDone = true; s_lockedAt = millis();
      }
    } else lockAt = 0;
    s_lockHolding = lockAt && !lockDone;

    // A preset key (not Off): tap = play it alone; held 3 s = save what's playing
    // (master, live changes, a combination) into it, with master back to 100 %
    // (or undo the save just made); let go between 0.4 and 3 s = nothing.
    static uint32_t presetAt = 0;
    const int hk = s_presetHoldKey;
    if (hk >= 0) {
      if (!presetAt) { presetAt = millis(); s_holdStart = presetAt; }
      const bool down = s_keysDown & (1u << hk);
      const uint32_t held = millis() - presetAt;
      s_presetHolding = down && held >= HOLD_SHOW_MS;
      if (down && held >= RENAME_HOLD_MS && s_renTap && s_renKey == hk) {       // the name it offers, held: type one
        if (!s_locked && presetForKey(hk) == s_renPreset) { s_kbKey = hk; s_kbPreset = s_renPreset; s_kb.begin(s_renName, millis()); }
        s_renKey = s_sceneKey = -1; s_renTap = false;
        s_presetHoldKey = -1; s_presetHolding = false; presetAt = 0;
      } else if (down && held >= SAVE_HOLD_MS) {
        if (dmx::mode() != dmx::Mode::Console && !s_locked) {
          const int n = presetForKey(hk);
          s_renKey = -1; s_renTap = false; s_failKey = -1;      // (an earlier refusal goes by s_savedAt too)
          if (emptyKey(hk)) saveNew(hk);
          else if (presets::undoByHold(n)) { s_undoneKey = hk; s_savedKey = -1; saveUndone(n); }
          else {
            String nm = s_suggest ? presets::suggestStage(n) : String();         // (after the save only n is playing)
            if (s_suggest && !nm.length()) nm = presets::get(n).name;            // no new one: its own, to hold for the keyboard
            presets::saveFromStage(n, "on the deck"); s_undoneKey = -1; s_savedKey = hk;
            if (nm.length()) {
              strlcpy(s_renName, nm.c_str(), sizeof(s_renName)); s_renPreset = n; s_renAt = 0; s_renKey = hk;
            }
          }
          s_savedAt = millis();
        }
        s_presetHoldKey = -1; s_presetHolding = false; presetAt = 0;
      } else if (!down) {
        // A tap plays it. A hold let go early (the key already showed "Hold")
        // does nothing, so it doesn't count as a change on stage and a pending
        // undo stays available.
        if (held < 400 && !emptyKey(hk)) {
          const int n = presetForKey(hk);
          if (s_renTap && s_renKey == hk) { if (n == s_renPreset) presets::rename(n, s_renName); }   // takes the name, plays nothing
          else if (presets::isZone(n)) presets::toggle(n); else presets::recall(n);
        }
        s_presetHoldKey = -1; s_presetHolding = false; presetAt = 0;
      }
    } else presetAt = 0;                 // (a hold can end early: its key was used as Shift)
    if (const int ok = s_offKey; ok >= 0 && !(s_keysDown & (1u << ok))) { s_offKey = -1; if (!s_locked) presets::recall(1); }
    if (const int rk = s_renKey; rk >= 0) {
      const bool down = s_keysDown & (1u << rk);
      if (!s_renAt) { if (!down) { const uint32_t a = s_savedAt + SAVED_MS, now = millis(); s_renAt = ((int32_t)(now - a) > 0 ? now : a) | 1; } }
      else if (s_renTap) { if (!down) { s_renKey = -1; s_renTap = false; } }          // taken, or held and let go
      else if ((int32_t)(millis() - s_renAt) >= (int32_t)RENAME_MS) s_renKey = -1;
    }
    { const int sk = s_sceneKey; if (sk >= 0 && !(s_keysDown & (1u << sk))) s_sceneKey = -1; }
    { const int tk = s_trimKey; if (tk >= 0 && !(s_keysDown & (1u << tk))) s_trimKey = -1; }   // trim key let go

    // A house light key: see PIN_HOLD_MS. Let go in between = nothing.
    if (const int hh = s_houseHoldKey; hh >= 0) {
      const uint32_t held = millis() - s_houseHoldAt;
      const bool down = s_keysDown & (1u << hh);
      if (!down || held >= PIN_HOLD_MS) {
        s_houseHoldKey = -1;
        if (down) { if (!s_locked) housePin(hh); }
        else if (held < PIN_SHOW_MS + 50) houseTap(hh);
      }
    }

    // Polling: ask for the key report over the control channel (HID GET_REPORT, input).
    static uint32_t pollAt = 0;
    if (s_pollKeys && millis() - pollAt >= 25) {
      pollAt = millis();
      uint8_t r[64] = {};
      static uint32_t pollErrs = 0;
      if (control(0xA1, 0x01, 0x0100 | 0x01, r, sizeof(r))) processKeys(r, sizeof(r));
      else if (pollErrs++ < 3) logf("key poll failed: %s", statusName(s_ctlX->status));
      if (uxQueueMessagesWaiting(s_events)) continue;
    }

    if (blinkPhase < 0 && s_brightDirty.exchange(false)) {
      uint8_t b[32] = { 0x03, 0x08, backlight(s_bright) };
      if (!setFeature(b, 32)) { s_errors++; s_brightDirty = true; }
    }

    // Hand-back from the console: blink the whole deck by dipping its backlight
    // to black and back (one tiny command each way, so all keys at once). Going
    // dark adds no light to a dark room, and shows at any brightness setting.
    const uint32_t hb = dmx::handbacks();
    if (hb != lastHb) { lastHb = hb; if (presets::blinks() > 0) { blinkPhase = 0; phaseAt = 0; } }
    if (blinkPhase >= 0 && (!phaseAt || millis() - phaseAt >= BLINK_MS)) {
      if (phaseAt && ++blinkPhase >= presets::blinks() * 2) { blinkPhase = -1; s_brightDirty = true; }
      else {
        uint8_t b[32] = { 0x03, 0x08, (uint8_t)(blinkPhase % 2 == 0 ? 0 : backlight(s_bright)) };
        setFeature(b, 32);
        phaseAt = millis();
      }
    }

    bool allSent = true;
    for (int k = 0; k < KEYS && s_ready; k++) {
      const Face f = faceFor(k);
      if (s_sentOk[k] && f == s_sent[k]) continue;
      if (sendKey(k, f)) { s_sent[k] = f; s_sentOk[k] = true; }
      else { s_errors++; allSent = false; break; }
      // Presses wait for no more than one key image.
      if (uxQueueMessagesWaiting(s_events)) { allSent = false; break; }
    }
    if (!allSent) continue;
    if (full) { full = false; s_fullMs = millis() - fullT0; logf("all %d keys drawn in %lu ms", KEYS, (unsigned long)s_fullMs); }
  }
}

void begin() {
  loadBrightness();
  s_prevVprintf = esp_log_set_vprintf(idfLog);
  s_events  = xQueueCreate(16, sizeof(Event));
  s_outDone = xSemaphoreCreateBinary();
  s_ctlDone = xSemaphoreCreateBinary();
  if (usb_host_transfer_alloc(IN_MAX, 0, &s_inX) != ESP_OK ||
      usb_host_transfer_alloc(IMG_REPORT, 0, &s_outX) != ESP_OK ||
      usb_host_transfer_alloc(sizeof(usb_setup_packet_t) + IMG_REPORT, 0, &s_ctlX) != ESP_OK) {
    setInfo(State::Error, "Out of memory for USB"); return;
  }
  xTaskCreatePinnedToCore(clientTask, "usb-client", 4096, nullptr, 3, &s_clientTask, 0);
  xTaskCreatePinnedToCore(libTask, "usb-lib", 4096, nullptr, 3, nullptr, 0);
  xTaskCreatePinnedToCore(deckTask, "deck", 8192, nullptr, 2, nullptr, 0);
}

bool supported() { return true; }
bool connected() { return s_ready; }

static void jsonStr(String &j, const char *k, const String &v) {
  j += ",\""; j += k; j += "\":\"";
  for (char c : v) { if (c == '"' || c == '\\') j += '\\'; j += c; }
  j += '"';
}

String json() {
  String j = "{\"sup\":true,\"on\":" + String(s_ready ? "true" : "false");
  j += ",\"st\":\"" + String(stateName(s_state)) + "\",\"br\":" + String((int)s_bright);
  j += ",\"keys\":" + String((unsigned long)s_keysDown) + ",\"presses\":" + String((unsigned long)s_presses);
  j += ",\"last\":" + String((int)s_lastKey) + ",\"keyMs\":" + String((unsigned long)s_keyMs);
  j += ",\"fullMs\":" + String((unsigned long)s_fullMs) + ",\"jpg\":" + String((unsigned long)s_lastJpg);
  j += ",\"err\":" + String((unsigned long)s_errors) + ",\"poll\":" + String(s_pollKeys ? "true" : "false");
  std::lock_guard<std::mutex> lk(infoMtx);
  jsonStr(j, "model", s_model); jsonStr(j, "pid", s_pid); jsonStr(j, "speed", s_speed);
  jsonStr(j, "serial", s_serial); jsonStr(j, "fw", s_fw); jsonStr(j, "msg", s_msg);
  j += ",\"log\":[";
  char lines[LOG_LINES][LOG_LEN]; int next;
  portENTER_CRITICAL(&logMux);
  memcpy(lines, s_log, sizeof(lines)); next = s_logNext;
  portEXIT_CRITICAL(&logMux);
  bool first = true;
  for (int i = 0; i < LOG_LINES; i++) {
    const char *l = lines[(next + i) % LOG_LINES];
    if (!l[0]) continue;
    String v; for (const char *c = l; *c; c++) { if (*c == '"' || *c == '\\') v += '\\'; if ((uint8_t)*c >= 32) v += *c; }
    j += first ? "\"" : ",\""; j += v; j += '"'; first = false;
  }
  return j + "]}";
}

}  // namespace deck

#endif
