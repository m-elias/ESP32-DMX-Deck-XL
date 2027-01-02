// ESP32-DMX-Deck-XL — presets and DMX channel settings
// SPDX-License-Identifier: GPL-3.0-or-later
#include "presets.h"
#include "dmx.h"
#include "src/webui/net.h"            // jsonEscape
#include "house.h"
#include "autoname.h"
#include <Preferences.h>
#include <mutex>

namespace presets {

static Preferences prefs;
static std::mutex  mtx;
static Preset       s_preset[COUNT];
static int         s_active = 0;           // the preset last recalled or added (lead of a combination)
// The zones a scene was saved with (bit n = zone n): while it plays their keys are lit, and a
// tap takes that zone's lights out of it (s_out) or puts them back. The scene's own levels
// already have the zones in them.
static uint32_t    s_in[COUNT + 1];
static volatile uint32_t s_out = 0;
static uint32_t    s_combo = 0;            // presets playing: bit n = preset n (2+ bits = combined)
static uint32_t    s_zones = 0;            // presets that are zones: bit n = preset n
static inline uint32_t pbit(int n) { return 1u << n; }
static volatile uint32_t s_version = 1;
static int         s_first = 1;
static volatile int s_count = CHANNELS_DEFAULT;   // channels in use (the rest are stored, not sent)
static String      s_chName[CHANNELS];
static uint16_t    s_defaultFade = 30;      // 3.0 s
static uint16_t    s_fastDs = 5, s_slowDs = 80;   // 0.5 s, 8 s
static int         s_masterStep = 10;       // %
static bool        s_grand = false;         // Lights -/+ stays across presets (a grand master)
static int         s_handback = 0, s_blinks = 2;
static volatile bool s_held = false;
static int         s_lastPreset = 1;           // last preset recalled before the console took over
static uint32_t    s_lastCombo = 0;            // ... and what was combined with it
static int         s_powerOn = 1;             // 0 Off, 1 last preset + master
static int         s_savedPreset = 1, s_savedMaster = 100;   // as stored, to skip needless writes
static bool        s_restoring = false;     // power-up: what's stored stays as it is
static uint32_t    s_savedCombo = 0;          // 0 = one preset, else the presets combined
static volatile uint32_t s_masterChangedAt = 0;
static volatile bool s_manual = false;
// Something was turned off by hand (zones, house lights, a single light): when that leaves
// everything off, Off is what's playing. 0 = nothing to check.
static volatile uint32_t s_offCheck = 0;
// Undo (one level) and "has anything changed on stage since the save"
static Preset   s_undoPrev;
static uint32_t s_undoIn = 0;                 // ... and its zones
static int      s_undoN = 0;
static uint32_t s_undoAt = 0;                 // when the last save happened
static volatile uint32_t s_stageChanges = 0;  // bumped by recalls, Lights -/+, live faders
static uint32_t s_undoStage = 0;              // ...as it was at the last save
// Before saving preset n: keep its old version. Saving the same preset again
// within 30 s (adjust, save, adjust, save) keeps the version from before the first.
static void keepForUndo(int n) {
  house::keepForUndo(n);
  if (!(s_undoN == n && millis() - s_undoAt < 30000)) { s_undoPrev = s_preset[n - 1]; s_undoIn = s_in[n]; s_undoN = n; }
  s_undoAt = millis();
}


// ---- fade engine (runs on the DMX task, ~40 steps a second) ----
static portMUX_TYPE fmux = portMUX_INITIALIZER_UNLOCKED;
static float    f_from[CHANNELS], f_to[CHANNELS];   // crossfade start/end (end = preset at 100%)
// Trim per preset while it plays (deck: hold its key, press Lights -/+), in %:
// scales that preset's channels only. Back to 100 % when it's recalled alone.
static int16_t s_trimD[COUNT + 1];                  // trim - 100 (0 = untrimmed)
static uint32_t f_start = 0, f_dur = 0;
static volatile bool f_fading = false;
// Soft start: a channel coming up from dark eases in (slow start, then catches
// up) and takes at least SOFT_MIN_MS, so cold tungsten filaments warm gently.
// Lit channels and fades down keep their exact timing.
constexpr uint32_t SOFT_MIN_MS = 500;
constexpr float    SOFT_FROM = 3.0f;                  // "dark": below about 1 %
static bool     f_soft[CHANNELS];
static uint8_t  s_maxPct[CHANNELS];                  // per-channel maximum output, %
static uint8_t capOut(int i, float v) {             // final output level for channel i
  const float cap = s_maxPct[i] >= 100 ? 255.0f : s_maxPct[i] * 2.55f;
  if (v > cap) v = cap; if (v < 0) v = 0;
  return (uint8_t)lroundf(v);
}
// Where channel i is at time now (fmux held).
static float fadeAt(int i, uint32_t now, bool &busy) {
  const uint32_t el = now - f_start;
  if (f_soft[i]) {
    const uint32_t dur = f_dur > SOFT_MIN_MS ? f_dur : SOFT_MIN_MS;
    float t = (float)el / dur; if (t < 1) busy = true; else t = 1;
    t = t * t * (3 - 2 * t);                           // ease in and out
    return f_from[i] + (f_to[i] - f_from[i]) * t;
  }
  float t = f_dur ? (float)el / f_dur : 1.0f; if (t < 1) busy = true; else t = 1;
  return f_from[i] + (f_to[i] - f_from[i]) * t;
}
static volatile bool f_engaged = false;   // the engine owns the preset channels (after a recall)
static int      s_master = 100;             // target %
static float    m_now = 100, m_from = 100;  // master ramps over 250 ms
static uint32_t m_start = 0;
static bool     m_ramping = false;
static int      s_fadeMode = 1;             // Normal

void recall(int n);
static void recallMask(uint32_t mask, int lead, bool keepTrim = false, int fadeDs = -1, bool house = true);
static void logf(const char *fmt, ...);

// Console hand-off (runs on the DMX task).
static void modeHook(dmx::Mode from, dmx::Mode to) {
  if (to == dmx::Mode::Console) {
    if (s_active) { s_lastPreset = s_active; s_lastCombo = s_combo; }
    portENTER_CRITICAL(&fmux); f_fading = false; m_ramping = false; portEXIT_CRITICAL(&fmux);
    return;
  }
  // Back to Presets: start from exactly what the console was sending.
  dmx::copyInputToOutput();
  portENTER_CRITICAL(&fmux);
  for (int i = 0; i < CHANNELS; i++) f_to[i] = i < s_count ? dmx::inputLevel(s_first + i) : 0;
  f_fading = false; f_engaged = true; if (!s_grand) { s_master = 100; m_now = 100; } m_ramping = false;
  portEXIT_CRITICAL(&fmux);
  s_manual = false;
  if (s_handback == 1) recall(1);
  else if (s_handback == 2) recallMask(s_lastCombo ? s_lastCombo : pbit(s_lastPreset), s_lastPreset);
  else { s_active = 0; s_combo = 0; s_held = true; logf("holding the console's last look"); }
}

static void frameHook(uint32_t now) {
  if (!f_engaged) return;
  float lv[CHANNELS], m;
  bool write = false;
  portENTER_CRITICAL(&fmux);
  if (f_fading) {
    bool busy = false;
    for (int i = 0; i < CHANNELS; i++) lv[i] = fadeAt(i, now, busy);
    if (!busy) f_fading = false;
    write = true;
  } else {
    for (int i = 0; i < CHANNELS; i++) lv[i] = f_to[i];
  }
  if (m_ramping) {
    float t = (float)(now - m_start) / 250;
    if (t >= 1) { t = 1; m_ramping = false; }
    m_now = m_from + (s_master - m_from) * t;
    write = true;
  }
  m = m_now;
  portEXIT_CRITICAL(&fmux);
  if (!write) return;
  const int n = s_count;
  for (int i = 0; i < n; i++) dmx::set(s_first + i, capOut(i, lv[i] * m / 100.0f));
}

static void logf(const char *fmt, ...) {
  char buf[160];
  va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
  Serial.printf("[%7.1fs] presets: %s\r\n", millis() / 1000.0, buf);
}

static void defaults(int n, Preset &s) {
  memset(&s, 0, sizeof(s));
  if (n == 1) strcpy(s.name, "Off");
  else snprintf(s.name, sizeof(s.name), "Preset %d", n);
  s.fadeDs = FADE_DEFAULT;
  s.operatorEdit = n >= 3;          // 1 (Off) and 2 admin-only by default
}

// A preset as stored ("s1"..). Names were up to 14 characters before v0.16; this keeps that
// layout, so going back to an older firmware keeps the presets. A longer name is also
// stored in full by itself ("l1"..), used while it starts with the short one.
constexpr int SHORT_NAME = 14;
struct Stored {
  char     name[SHORT_NAME + 1];
  uint16_t level[CHANNELS];
  uint16_t fadeDs;
  uint8_t  operatorEdit;
};
static_assert(sizeof(Stored) == 116, "the layout presets are stored in");
static void store(int n) {
  const Preset &s = s_preset[n - 1];
  Stored o; memset(&o, 0, sizeof(o));
  strlcpy(o.name, s.name, sizeof(o.name));
  memcpy(o.level, s.level, sizeof(o.level));
  o.fadeDs = s.fadeDs; o.operatorEdit = s.operatorEdit;
  char key[4]; snprintf(key, sizeof(key), "l%d", n);
  if (strlen(s.name) > SHORT_NAME) prefs.putString(key, s.name);
  else if (prefs.isKey(key)) prefs.remove(key);
  key[0] = 's';
  prefs.putBytes(key, &o, sizeof(o));
}
static void storeIn(int n, uint32_t zones) {
  zones &= ~(pbit(n) | 3u);
  if (zones == s_in[n]) return;
  s_in[n] = zones;
  char key[4]; snprintf(key, sizeof(key), "z%d", n);
  if (zones) prefs.putUInt(key, zones); else prefs.remove(key);
}
static void loadLongName(int n, Preset &s) {
  char key[4]; snprintf(key, sizeof(key), "l%d", n);
  if (!prefs.isKey(key)) return;
  const String full = prefs.getString(key);
  if (!strncmp(full.c_str(), s.name, SHORT_NAME)) strlcpy(s.name, full.c_str(), sizeof(s.name));
}

// ... and before the number of channels became a setting (16 levels).
struct PresetV1 {
  char     name[SHORT_NAME + 1];
  uint16_t level[16];
  uint16_t fadeDs;
  uint8_t  operatorEdit;
};

void begin() {
  prefs.begin("scenes", false);   // storage name kept from before the rename (keeps saved presets)
  for (int n = 1; n <= COUNT; n++) {
    Preset &s = s_preset[n - 1];
    char key[4]; snprintf(key, sizeof(key), "s%d", n);
    const size_t len = prefs.getBytesLength(key);
    Stored d;
    if (len == sizeof(d) && prefs.getBytes(key, &d, sizeof(d)) == sizeof(d)) {
      memset(&s, 0, sizeof(s));
      d.name[SHORT_NAME] = 0;
      strlcpy(s.name, d.name, sizeof(s.name)); memcpy(s.level, d.level, sizeof(s.level));
      s.fadeDs = d.fadeDs; s.operatorEdit = d.operatorEdit;
      loadLongName(n, s);
    }
    else if (len == sizeof(PresetV1)) {             // saved by v0.12 or earlier: 16 levels
      PresetV1 o; prefs.getBytes(key, &o, sizeof(o));
      memset(&s, 0, sizeof(s));
      o.name[SHORT_NAME] = 0;
      strlcpy(s.name, o.name, sizeof(s.name)); memcpy(s.level, o.level, sizeof(o.level));
      s.fadeDs = o.fadeDs; s.operatorEdit = o.operatorEdit;
      store(n);
    } else defaults(n, s);
    for (uint16_t &l : s.level) l = min(l, LEVEL_MAX);
    s.name[PRESET_NAME_MAX] = 0;
    key[0] = 'z'; s_in[n] = prefs.isKey(key) ? prefs.getUInt(key, 0) & (pbit(COUNT + 1) - 1) & ~3u : 0;
  }
  defaults(1, s_preset[0]);          // Off is fixed
  // Zones: by default presets 9-16, so a new device's deck has Off + 2-8 on row 1
  // and 9-16 on row 2.
  uint32_t defZones = 0; for (int n = 9; n <= 16 && n <= COUNT; n++) defZones |= pbit(n);
  s_zones = prefs.getUInt("zones", defZones) & ((pbit(COUNT + 1) - 1) & ~3u);
  s_first = prefs.getInt("first", 1);
  s_count = constrain(prefs.getInt("chcount", CHANNELS_DEFAULT), 1, CHANNELS);
  if (s_first + s_count - 1 > dmx::UNIVERSE) s_first = dmx::UNIVERSE - s_count + 1;
  s_defaultFade = prefs.getUShort("fade", 30);
  s_fastDs = prefs.getUShort("fast", 5);
  s_slowDs = prefs.getUShort("slow", 80);
  s_masterStep = prefs.getInt("mstep", 10);
  s_grand = prefs.getBool("mgrand", false);
  s_handback = prefs.getInt("hback", 0);
  s_blinks = prefs.getInt("blinks", 2);
  s_powerOn = prefs.getInt("pwron", 1);
  s_savedPreset = constrain(prefs.getInt("last", 1), 1, COUNT);
  s_savedCombo = prefs.getUInt("lastc", 0) & ((pbit(COUNT + 1) - 1) & ~3u);
  if (!(s_savedCombo & pbit(s_savedPreset))) s_savedCombo = 0;
  s_savedMaster = constrain(prefs.getInt("lastm", 100), 0, MASTER_MAX);
  s_active = 1; s_combo = pbit(1);            // start-up: everything at 0 = preset 1 (Off)
  dmx::setFrameHook(frameHook);
  dmx::setModeHook(modeHook);
  memset(s_maxPct, 100, sizeof(s_maxPct));
  const size_t mlen = prefs.getBytesLength("chmax");          // 16 bytes before v0.13
  if (mlen && mlen <= sizeof(s_maxPct)) prefs.getBytes("chmax", s_maxPct, mlen);
  for (uint8_t &m : s_maxPct) m = constrain(m, 10, 100);
  String names = prefs.getString("chnames", "");
  int from = 0;
  for (int i = 0; i < CHANNELS; i++) {
    int nl = names.indexOf('\n', from);
    s_chName[i] = names.substring(from, nl < 0 ? names.length() : nl);
    from = nl < 0 ? names.length() : nl + 1;
  }
  logf("%d presets on DMX channels %d-%d", COUNT, s_first, s_first + s_count - 1);

  // Power-up: fade back in to where we were (a power blip mid-service then
  // looks deliberate). If the console is sending, it takes over as usual.
  // The master comes back after the recall, which resets it. With a grand master
  // it also comes back on Off: the next preset plays at that brightness.
  // House lights aren't touched here: they keep their own state.
  if (s_powerOn == 1 && (s_savedPreset > 1 || s_grand)) {
    if (s_savedPreset > 1) {
      s_lastPreset = s_savedPreset;
      s_restoring = true;
      recallMask(s_savedCombo ? s_savedCombo : pbit(s_savedPreset), s_savedPreset);
      s_restoring = false;
    }
    if (s_savedMaster != 100) {
      portENTER_CRITICAL(&fmux); s_master = s_savedMaster; m_now = s_savedMaster; m_ramping = false; portEXIT_CRITICAL(&fmux);
    }
    logf("power-up: back to preset %d%s at %d%%", s_savedPreset, s_savedCombo ? " (combined)" : "", s_savedMaster);
  }
}

int powerOnMode() { return s_powerOn; }

// Remember where we are for the next power-up. A preset number is a few
// bytes, and NVS spreads its writes, so a write per recall is harmless.
// The master goes with it: 100 % after a recall or save, or where a grand master stands.
static void rememberPreset(int n, uint32_t combo) {
  if (s_restoring) return;
  if (n != s_savedPreset) { s_savedPreset = n; prefs.putInt("last", n); }
  if (combo != s_savedCombo) { s_savedCombo = combo; prefs.putUInt("lastc", combo); }
  if (s_master != s_savedMaster) { s_savedMaster = s_master; prefs.putInt("lastm", s_master); }
}

void checkOff() { s_offCheck = millis() | 1; }
// Goes by the levels set, so Lights -/+ at 0 % (the master, or a zone's own) isn't off.
static void offLoop() {
  if (!s_offCheck) return;
  if (dmx::mode() == dmx::Mode::Console || (s_combo == pbit(1) && !s_manual)) { s_offCheck = 0; return; }
  bool fading, dark = true;
  portENTER_CRITICAL(&fmux);
  fading = f_fading;
  for (int i = 0; i < s_count; i++) dark &= f_to[i] < 0.5f;
  portEXIT_CRITICAL(&fmux);
  if (fading) { s_offCheck = millis() | 1; return; }           // let it finish first
  for (int n = 2; n <= COUNT; n++) if (s_trimD[n] == -100 && lit(n)) dark = false;
  if (dark && !house::unpinnedOn()) {
    recallMask(pbit(1), 1, false, 0, false);                   // the lights stay as they are, also ones Off turns on
    rememberPreset(1, 0);
    house::nowOff();
    logf("everything is off: Off is playing");
  } else if (millis() - s_offCheck > 5000) s_offCheck = 0;     // a light can take a moment to report
}

void loop() {
  offLoop();
  const uint32_t t = s_masterChangedAt;
  if (t && millis() - t > 2000) {
    s_masterChangedAt = 0;
    if (s_master != s_savedMaster) { s_savedMaster = s_master; prefs.putInt("lastm", s_master); }
  }
}

const Preset &get(int n) { return s_preset[constrain(n, 1, COUNT) - 1]; }

bool canEdit(int n, auth::Role role) {
  if (n < 2 || n > COUNT) return false;               // Off can't be edited
  if (role == auth::Role::Admin) return true;
  return role == auth::Role::User && s_preset[n - 1].operatorEdit;
}

String save(int n, const String &name, const uint16_t *levels, uint16_t fadeDs,
            int operatorEdit, auth::Role role, int zone) {
  if (n == 1) return "Preset 1 (Off) can't be changed.";
  if (n < 2 || n > COUNT) return "No such preset.";
  if (!canEdit(n, role)) return "Only the admin can edit this preset.";
  String nm = name; nm.trim();
  if (nm.isEmpty()) return "Give the preset a name.";
  if (nm.length() > PRESET_NAME_MAX) return "Preset names can be up to " + String(PRESET_NAME_MAX) + " characters.";
  if (fadeDs != FADE_DEFAULT && fadeDs > 600) return "Fade time can be up to 60 s.";
  std::lock_guard<std::mutex> lk(mtx);
  keepForUndo(n); s_undoStage = s_stageChanges;
  Preset &s = s_preset[n - 1];
  strlcpy(s.name, nm.c_str(), sizeof(s.name));
  for (int i = 0; i < CHANNELS; i++) s.level[i] = min(levels[i], LEVEL_MAX);
  s.fadeDs = fadeDs;
  if (operatorEdit >= 0 && role == auth::Role::Admin) s.operatorEdit = operatorEdit ? 1 : 0;
  if (zone >= 0 && role == auth::Role::Admin && (bool)zone != isZone(n)) {
    s_zones = zone ? s_zones | pbit(n) : s_zones & ~pbit(n);
    prefs.putUInt("zones", s_zones);
  }
  store(n);
  uint32_t in = s_in[n];                                      // zones edited out of a scene don't light with it
  for (int z = 2; z <= COUNT; z++) {
    if (!(in & pbit(z))) continue;
    bool any = false;
    for (int i = 0; i < CHANNELS; i++) any |= s.level[i] && s_preset[z - 1].level[i];
    if (!any) in &= ~pbit(z);
  }
  storeIn(n, isZone(n) ? 0 : in);
  s_version++;
  logf("preset %d \"%s\" saved", n, s.name);
  return String();
}

void recall(int n) { if (n >= 1 && n <= COUNT) recallMask(pbit(n), n); }

// One preset, or several combined: each channel goes to its highest level among
// them (house lights: On wins over Off, dimmers take the highest). Fades with
// the lead preset's time (the one just tapped). keepTrim: presets staying in keep
// their trim (combining); fadeDs >= 0: a trim change (stage only, quick, no log).
// house false: only zones change, so the house lights stay as they are.
// The zones the scenes in mask were saved with, except ones already in mask by themselves.
static uint32_t zonesIn(uint32_t mask) {
  uint32_t z = 0;
  for (int n = 2; n <= COUNT; n++) if ((mask & pbit(n)) && !isZone(n)) z |= s_in[n];
  return z & s_zones & ~mask;
}
// Preset n's level for channel i, without the zones taken out of it and with its zones' trims.
static uint16_t levelIn(int n, int i) {
  const uint16_t v = s_preset[n - 1].level[i];
  const uint32_t in = isZone(n) ? 0 : s_in[n] & s_zones;
  if (!v || !in) return v;
  bool out = false;
  float top = 0, trimmed = 0;                                 // highest among its zones with this channel, before and after trims
  for (int z = 2; z <= COUNT; z++) {
    const uint16_t zl = in & pbit(z) ? s_preset[z - 1].level[i] : 0;
    if (!zl) continue;
    if (s_out & pbit(z)) { out = true; continue; }
    top = max(top, (float)zl);
    trimmed = max(trimmed, zl * (100 + s_trimD[z]) / 100.0f);
  }
  if (!top) return out ? 0 : v;                               // no zone has it, or only ones taken out
  return min<long>(LEVEL_MAX, lroundf(v * trimmed / top));
}
static uint16_t fadeOf(int n) {
  const uint16_t own = s_preset[n - 1].fadeDs;
  return s_fadeMode == 0 ? s_fastDs : s_fadeMode == 2 ? s_slowDs : own == FADE_DEFAULT ? s_defaultFade : own;
}
static void recallMask(uint32_t mask, int lead, bool keepTrim, int fadeDs, bool house) {
  if (lead < 1 || lead > COUNT) return;
  mask |= pbit(lead);
  if (mask & pbit(1) && mask != pbit(1)) mask &= ~pbit(1);      // Off doesn't combine
  if (dmx::mode() == dmx::Mode::Console) { logf("recall %d ignored: the console is in control", lead); return; }
  s_held = false; s_offCheck = 0;
  const Preset &s = s_preset[lead - 1];
  const bool trimOnly = fadeDs >= 0;
  const uint16_t ds = trimOnly ? fadeDs : fadeOf(lead);
  if (!keepTrim) s_out = 0;
  s_out &= zonesIn(mask);
  const uint32_t litNow = mask | (zonesIn(mask) & ~s_out);
  for (int n = 1; n <= COUNT; n++) if (!keepTrim || !(litNow & pbit(n))) s_trimD[n] = 0;
  uint16_t lv[CHANNELS] = {0};
  for (int n = 1; n <= COUNT; n++)
    if (mask & pbit(n))
      for (int i = 0; i < CHANNELS; i++)
        lv[i] = max<uint16_t>(lv[i], min<long>(LEVEL_MAX, lroundf(levelIn(n, i) * (100 + s_trimD[n]) / 100.0f)));
  portENTER_CRITICAL(&fmux);
  // From whatever is on stage now (master included) to the preset(s) at 100%.
  // (A grand master scales the output; the fade works below it.)
  const float mm = s_grand ? max(m_now, 1.0f) / 100.0f : 1.0f;
  for (int i = 0; i < CHANNELS; i++) {
    f_from[i] = i < s_count ? dmx::get(s_first + i) / mm : 0; f_to[i] = lv[i];
    f_soft[i] = f_from[i] < SOFT_FROM && f_to[i] > f_from[i];
  }
  f_start = millis(); f_dur = ds * 100UL; f_fading = true; f_engaged = true;
  if (!s_grand && !trimOnly) { s_master = 100; m_now = 100; m_ramping = false; }   // grand master (or a trim): it stays
  portEXIT_CRITICAL(&fmux);
  const bool multi = mask & (mask - 1);
  s_active = lead; s_combo = mask; s_manual = false; s_stageChanges++;
  if (trimOnly) return;                                       // stage only; house lights as they are
  s_masterChangedAt = 0;
  rememberPreset(lead, multi ? mask : 0);
  if (!house) house::keepAll();
  else {
    if (multi) house::recallMask(mask, ds); else house::recall(lead, ds);
    if (s_grand && s_master != 100) house::masterAfterRecall(s_master, ds);
  }
  if (multi) {
    String list; for (int n = 2; n <= COUNT; n++) if (mask & pbit(n)) { if (list.length()) list += '+'; list += String(n); }
    logf("recall presets %s combined, fade %.1f s (%s)%s", list.c_str(), ds / 10.0, fadeModeName(),
         dmx::forcedOff() ? " (output is forced off)" : "");
  } else
    logf("recall preset %d \"%s\", fade %.1f s (%s)%s", lead, s.name, ds / 10.0, fadeModeName(),
         dmx::forcedOff() ? " (output is forced off)" : "");
}

// Add n to what's playing, or take it out if it's in (deck: hold a lit key and tap
// others; web: long-press). Off always plays alone; taking out the last zone is Off for the stage
// (the last scene: nothing).
void toggle(int n) {
  if (n < 1 || n > COUNT) return;
  if (n == 1) { recall(1); return; }
  uint32_t base = s_combo;
  if (!base || base == pbit(1) || s_held) { recall(n); return; }
  if (zonesIn(base) & pbit(n)) {                              // a zone the playing scene was saved with
    s_out ^= pbit(n);
    recallMask(base, s_active, true, fadeOf(n));               // stage only: house lights stay
    if (s_out & pbit(n)) checkOff();
    logf("zone %d \"%s\" %s", n, s_preset[n - 1].name, s_out & pbit(n) ? "taken out of the scene" : "back in the scene");
    return;
  }
  const uint32_t m = base ^ pbit(n);
  if (!m) { if (isZone(n)) recallMask(pbit(1), 1, false, -1, false); return; }   // the only zone: Off, house lights as they are
  if (m & pbit(n)) recallMask(m, n, true, -1, !isZone(n));      // added: it leads
  else {                                                      // taken out: lead is another one
    int lead = s_active;
    if (!(m & pbit(lead))) for (lead = COUNT; lead > 1 && !(m & pbit(lead)); lead--) {}
    recallMask(m, lead, true, -1, !isZone(n));
    checkOff();
  }
}

// Lights -/+ for one lit zone only (deck: hold its key and press Lights -/+), also one that's
// lit as part of the playing scene.
void trim(int n, int dir) {
  if (!isZone(n) || !lit(n) || s_held || dmx::mode() == dmx::Mode::Console) return;
  int t = 100 + s_trimD[n];
  if (dir > 0) {                                              // stop once its brightest channel is at full on stage
    float top = 0;
    for (int m = 2; m <= COUNT; m++) {                        // its own levels, or the scene's it's in
      if (!(s_combo & pbit(m)) || (m != n && (isZone(m) || !(s_in[m] & pbit(n))))) continue;
      for (int i = 0; i < s_count; i++)
        if (s_preset[n - 1].level[i]) top = max(top, (float)s_preset[m - 1].level[i]);
    }
    if (!top || top * t / 100 * s_master / 100 >= 254.5f) return;
  }
  t = dir ? constrain(t + dir * (int)s_masterStep, 0, 400) : 100;   // 0: back to as saved
  if (t == 100 + s_trimD[n]) return;
  s_trimD[n] = t - 100;
  recallMask(s_combo, s_active, true, 3);                    // 0.3 s
  logf("preset %d \"%s\" at %d %% (the others as they are)", n, s_preset[n - 1].name, t);
}
int trimOf(int n) { return n >= 1 && n <= COUNT ? 100 + s_trimD[n] : 100; }
bool playing(int n) { return n >= 1 && n <= COUNT && (s_combo & pbit(n)); }
bool isZone(int n) { return n >= 2 && n <= COUNT && (s_zones & pbit(n)); }
// Its key is lit: playing by itself, or a zone of the scene that's playing.
bool lit(int n) { return playing(n) || (n >= 2 && n <= COUNT && (zonesIn(s_combo) & ~s_out & pbit(n))); }
bool anyZonePlaying() { return (s_combo & s_zones) || (zonesIn(s_combo) & ~s_out); }
void zonesOff() {
  const uint32_t m = s_combo & ~s_zones;
  if (!anyZonePlaying()) return;
  s_out |= zonesIn(m);                                        // also the ones in the scene
  if (!(m & ~pbit(1))) { recallMask(pbit(1), 1, false, -1, false); return; }   // only zones were playing: Off, house lights as they are
  int lead = s_active;
  if (!(m & pbit(lead))) for (lead = COUNT; lead > 1 && !(m & pbit(lead)); lead--) {}
  recallMask(m, lead, true, -1, false);
  checkOff();
}
void revert() {
  if (!s_combo || !s_manual || s_active < 1) return;
  recallMask(s_combo, s_active);
}
uint32_t zones() { return s_zones; }
bool combined() { return s_combo & (s_combo - 1); }

// The zones lit now, and the ones stored with a scene (backup, restore, web save).
uint32_t playingZones() { return (s_combo & s_zones) | (zonesIn(s_combo) & ~s_out); }
uint32_t zonesOf(int n) { return n >= 2 && n <= COUNT ? s_in[n] : 0; }
void setZonesOf(int n, uint32_t zones) {
  if (n < 2 || n > COUNT) return;
  std::lock_guard<std::mutex> lk(mtx);
  storeIn(n, isZone(n) ? 0 : zones & (pbit(COUNT + 1) - 1));
}
bool blank(int n) {
  if (n < 2 || n > COUNT) return false;
  char key[4]; snprintf(key, sizeof(key), "s%d", n);
  if (!prefs.isKey(key)) return true;
  for (uint16_t l : s_preset[n - 1].level) if (l) return false;
  return house::allLeave(n);
}
bool unused(int n) {
  if (n < 2 || n > COUNT) return false;
  Preset d; defaults(n, d);
  for (uint16_t l : s_preset[n - 1].level) if (l) return false;
  return !strcmp(d.name, s_preset[n - 1].name) && house::allLeave(n);
}
// ---- a name from what's on ----
// Not named yet: "Preset 7", "New Scene", "New Zone" ("New Zone 2").
static bool unnamed(int n) {
  const char *s = s_preset[n - 1].name;
  Preset d; defaults(n, d);
  return !strcmp(s, d.name) || !strncasecmp(s, "New Scene", 9) || !strncasecmp(s, "New Zone", 8);
}
// Zones (not n) whose lights are all on in lv, as bits; not one that's all in another of them.
static uint32_t zonesLit(int n, const uint16_t *lv) {
  uint32_t z = 0;
  auto has = [](int a, int i) { return s_preset[a - 1].level[i] > 0; };
  for (int m = 2; m <= COUNT; m++) {
    if (m == n || !isZone(m) || unnamed(m)) continue;
    bool any = false, all = true;
    for (int i = 0; i < s_count; i++) if (has(m, i)) { any = true; all &= lv[i] > 0; }
    if (any && all) z |= pbit(m);
  }
  const uint32_t lit = z;
  for (int a = 2; a <= COUNT; a++) for (int b = 2; b <= COUNT && (z & pbit(a)); b++) {
    if (a == b || !(lit & pbit(b))) continue;
    bool in = true, same = true;
    for (int i = 0; i < s_count; i++) { if (has(a, i) && !has(b, i)) in = false; same &= has(a, i) == has(b, i); }
    if (in && (!same || b < a)) z &= ~pbit(a);
  }
  return z;
}
static String nameFrom(int n, const autoname::Parts &scenes, uint32_t zones, const uint16_t *lv, const std::vector<autoname::Item> &lights) {
  std::vector<autoname::Item> v;
  const bool byLight = scenes.empty() && !zones;           // no scene or zone in it: the lights' own names
  if (!byLight) { for (int m = 2; m <= COUNT; m++) if (isZone(m) && m != n && !unnamed(m)) v.push_back({s_preset[m - 1].name, (zones & pbit(m)) != 0});
                  if (n >= 2 && (zones & pbit(n))) v.push_back({s_preset[n - 1].name, true}); }
  else for (int i = 0; i < s_count; i++) if (s_chName[i].length()) v.push_back({s_chName[i].c_str(), lv[i] > 0});
  std::string s = byLight ? autoname::make(scenes, v, lights, PRESET_NAME_MAX, "Lights")
                          : autoname::make(scenes, v, lights, PRESET_NAME_MAX);
  if (s.empty()) {                                         // a scene with everything off
    for (int i = 0; i < s_count; i++) if (lv[i]) return "";
    if (isZone(n) || autoname::onCount(lights)) return "";
    s = "All Off";
  }
  const std::string base = s;                              // another preset's name already: "Sermon 2"
  for (int k = 2; k < 100; k++) {
    bool taken = false;
    for (int m = 1; m <= COUNT; m++) taken |= m != n && isZone(m) == isZone(n) && !strcasecmp(s.c_str(), s_preset[m - 1].name);   // (a scene can be called as a zone)
    if (!taken) break;
    const std::string no = " " + std::to_string(k);
    s = autoname::cut(base, PRESET_NAME_MAX - no.size()) + no;
  }
  return String(s.c_str());
}
static std::vector<autoname::Item> zoneNames() {
  std::vector<autoname::Item> v;
  for (int m = 2; m <= COUNT; m++) if (isZone(m)) v.push_back({s_preset[m - 1].name, false});
  return v;
}
static bool zoneWord(const std::vector<autoname::Item> &zn, const std::string &w) {
  return autoname::isRun(w) || autoname::counted(w, "Zone") || autoname::counted(w, "Zones") || autoname::names(zn, w);
}
static bool houseWord(const std::vector<autoname::Item> &lights, const std::string &w) {
  return w == "House" || autoname::counted(w, "House") || autoname::names(lights, w);
}
// Scene n's name only says what's in it, as the names made here do ("Choir+2 House", "Sermon 2"): then
// it's made again from what's on now. Any other name is its own.
static bool madeName(int n, const std::vector<autoname::Item> &lights) {
  const std::vector<autoname::Item> zn = zoneNames();
  std::vector<autoname::Item> ch;
  for (int i = 0; i < s_count; i++) if (s_chName[i].length()) ch.push_back({s_chName[i].c_str(), false});
  auto known = [&](const std::string &w) {
    if (!strcasecmp(w.c_str(), "All Off")) return true;     // ("All off" up to v0.16.0-22)
    if (houseWord(lights, w) || zoneWord(zn, w) || autoname::names(ch, w) || autoname::counted(w, "Light") || autoname::counted(w, "Lights")) return true;
    for (int m = 2; m <= COUNT; m++) if (m != n && w == s_preset[m - 1].name) return true;
    return false;
  };
  for (const std::string &w : autoname::split(s_preset[n - 1].name)) {
    if (known(w)) continue;
    const size_t sp = w.find_last_not_of("0123456789");    // "Sermon 2"
    if (sp == std::string::npos || sp + 1 == w.size() || w[sp] != ' ' || !known(w.substr(0, sp))) return false;
  }
  return true;
}
// What's on now: a playing scene goes by its name only while it's as it was saved.
String suggestStage(int n) {
  if (n < 2 || n > COUNT) return "";
  const uint32_t from = s_combo & ~pbit(1);
  const std::vector<autoname::Item> hl = house::nameLights(String());
  const bool own = !unnamed(n) && (isZone(n) || !madeName(n, hl));   // n has a name of its own
  if (from == pbit(n) && own) return "";                   // saved into itself: keep it
  bool lit[CHANNELS] = {false}, in[CHANNELS] = {false};    // on now; in a scene that goes by its name
  portENTER_CRITICAL(&fmux);
  for (int i = 0; i < s_count; i++) lit[i] = f_to[i] >= 0.5f;
  portEXIT_CRITICAL(&fmux);
  autoname::Parts scenes; uint32_t zones = 0, named = 0, rest = 0;
  for (int m = 2; m <= COUNT; m++) {
    if (!(from & pbit(m))) continue;
    if (isZone(m)) { if (!unnamed(m)) zones |= pbit(m); else rest |= pbit(m); continue; }
    bool saved = !unnamed(m) && !madeName(m, hl) && house::asSaved(m);
    for (int i = 0; i < s_count; i++) saved &= lit[i] || !s_preset[m - 1].level[i];
    if (!saved && !(m == n && own)) { rest |= pbit(m); continue; }
    scenes.push_back(s_preset[m - 1].name); named |= pbit(m);
    for (int i = 0; i < s_count; i++) in[i] |= s_preset[m - 1].level[i] > 0;
  }
  uint16_t lv[CHANNELS] = {0};
  if (rest || !from) {                                     // the rest by the zones in it
    bool any = false, all = true;
    for (int i = 0; i < s_count; i++) {
      bool mine = !named;
      for (int m = 2; m <= COUNT; m++) mine |= (rest & pbit(m)) && s_preset[m - 1].level[i];
      lv[i] = lit[i] && mine ? 255 : 0; any |= lv[i] > 0;
    }
    const uint32_t z = zonesLit(n, lv) | zones;
    bool other[CHANNELS] = {false};                        // on, and in none of those zones
    for (int i = 0; i < s_count; i++) {
      bool on = !lv[i];
      for (int m = 2; m <= COUNT; m++) on |= (z & pbit(m)) && s_preset[m - 1].level[i];
      all &= on; other[i] = !on;
    }
    const std::vector<autoname::Item> zn = zoneNames();
    if (any && !all) for (int m = 2; m <= COUNT; m++) {    // not only zones: its name after all, but its zones and house lights as they are now
      if (!(rest & pbit(m)) || isZone(m) || unnamed(m)) continue;
      bool some = false;
      for (int i = 0; i < s_count; i++) some |= other[i] && s_preset[m - 1].level[i];
      const bool made = madeName(m, hl);
      autoname::Parts keep;
      if (some) for (const std::string &w : autoname::split(s_preset[m - 1].name)) if (!made || (!houseWord(hl, w) && !zoneWord(zn, w))) keep.push_back(w);
      if (keep.empty()) continue;
      scenes.push_back(autoname::join(keep));
      if (!made) named |= pbit(m);
      for (int i = 0; i < s_count; i++) in[i] |= s_preset[m - 1].level[i] && (!made || other[i]);
    }
    zones = z;
  }
  for (int m = 2; m <= COUNT; m++) {                       // a zone that's in such a scene anyway adds nothing
    if (!(zones & pbit(m)) || scenes.empty()) continue;
    bool more = false;
    for (int i = 0; i < s_count; i++) more |= s_preset[m - 1].level[i] && !in[i];
    if (!more) zones &= ~pbit(m);
  }
  const String s = nameFrom(n, scenes, zones, lv, house::nameLights(n, blank(n), named));
  return s.startsWith("All Off") && anyOn() ? String() : s;      // something is, but it has no name or stays out of n
}
String suggest(int n, const uint16_t *levels, const String &house) {
  if (n < 2 || n > COUNT) return "";
  return nameFrom(n, {}, zonesLit(n, levels), levels, house::nameLights(house));
}
void makeScene(int n) {
  if (n < 2 || n > COUNT || !isZone(n)) return;
  std::lock_guard<std::mutex> lk(mtx);
  s_zones &= ~pbit(n); prefs.putUInt("zones", s_zones);
}
String newName() {
  for (int k = 1;; k++) {
    const String s = k == 1 ? String("New Scene") : "New Scene " + String(k);
    bool taken = false;
    for (const Preset &p : s_preset) taken |= !strcasecmp(s.c_str(), p.name);
    if (!taken) return s;
  }
}
bool anyOn() {
  bool on = false;
  portENTER_CRITICAL(&fmux);
  for (int i = 0; i < s_count; i++) on |= f_engaged ? f_to[i] >= 0.5f : dmx::get(s_first + i) > 0;
  portEXIT_CRITICAL(&fmux);
  return on || house::unpinnedOn();
}
void rename(int n, const String &name) {
  if (n < 2 || n > COUNT || !name.length()) return;
  {
    std::lock_guard<std::mutex> lk(mtx);
    strlcpy(s_preset[n - 1].name, name.c_str(), sizeof(s_preset[n - 1].name));
    store(n);
  }
  s_version++;
  logf("preset %d named \"%s\" on the deck", n, name.c_str());
}

String remove(int n) {
  if (n < 2 || n > COUNT) return "Off can't be deleted.";
  const String name = s_preset[n - 1].name;
  {
    std::lock_guard<std::mutex> lk(mtx);
    defaults(n, s_preset[n - 1]);
    char key[4];
    for (char c : {'s', 'l'}) { snprintf(key, sizeof(key), "%c%d", c, n); if (prefs.isKey(key)) prefs.remove(key); }
    storeIn(n, 0);
    for (int m = 2; m <= COUNT; m++) if (s_in[m] & pbit(n)) storeIn(m, s_in[m] & ~pbit(n));
    if (s_zones & pbit(n)) { s_zones &= ~pbit(n); prefs.putUInt("zones", s_zones); }
    house::forget(n);
    if (s_undoN == n) s_undoN = 0;
  }
  // Playing: it's no longer part of that, but the lights stay.
  s_out &= ~pbit(n); s_trimD[n] = 0;
  s_lastCombo &= ~pbit(n); if (s_lastPreset == n) s_lastPreset = 1;
  if (s_combo & pbit(n)) {
    s_combo &= ~pbit(n); s_manual = true;
    if (s_active == n) for (s_active = COUNT; s_active > 0 && !(s_combo & pbit(s_active)); s_active--) {}
  }
  if (n == s_savedPreset || (s_savedCombo & pbit(n))) rememberPreset(s_active ? s_active : 1, s_combo & (s_combo - 1) ? s_combo : 0);
  s_version++; s_stageChanges++;
  logf("preset %d \"%s\" deleted", n, name.c_str());
  return "";
}
void lookChanged() { s_version++; s_stageChanges++; }        // (a hold then saves, not undoes)
void saveFromStage(int n, const char *where) {
  if (n < 2 || n > COUNT) return;                           // any preset but Off: what's playing goes into it
  if (dmx::mode() == dmx::Mode::Console) return;
  const uint32_t from = s_combo & ~pbit(1);                  // the preset(s) playing (not Off)
  const uint32_t zonesOn = playingZones();
  // The engine's levels times brightness, not the capped output: a preset
  // brightened past full keeps its balance.
  uint16_t lv[CHANNELS];
  memcpy(lv, s_preset[n - 1].level, sizeof(lv));             // hidden channels keep their levels
  portENTER_CRITICAL(&fmux);
  const float bakePct = s_grand ? 100.0f : m_now;            // grand master: presets keep their own levels
  for (int i = 0; i < s_count; i++) lv[i] = (uint16_t)min((long)LEVEL_MAX, lroundf(f_to[i] * bakePct / 100.0f));
  portEXIT_CRITICAL(&fmux);
  const bool fresh = blank(n);
  house::keepForUndo(n);
  if (from) house::mergeInto(n, from, fresh);                       // the house lights they set go in too
  house::bake(n, s_grand ? 100 : s_master, fresh);
  {
    std::lock_guard<std::mutex> lk(mtx);
    keepForUndo(n);
    Preset &s = s_preset[n - 1];
    memcpy(s.level, lv, sizeof(lv));
    store(n);
    storeIn(n, isZone(n) ? 0 : zonesOn);
  }
  portENTER_CRITICAL(&fmux);
  if (!s_grand) {                                            // the master is now in the preset: back to 100 %
    for (int i = 0; i < CHANNELS; i++) { f_to[i] = lv[i]; f_from[i] = lv[i]; }
    f_fading = false; f_engaged = true; s_master = 100; m_now = 100; m_ramping = false;
  }
  portEXIT_CRITICAL(&fmux);
  memset(s_trimD, 0, sizeof(s_trimD));                       // the trims are in the saved levels now
  s_masterChangedAt = 0; s_active = n; s_combo = pbit(n); s_out = 0; rememberPreset(n, 0); s_manual = false;
  s_undoStage = ++s_stageChanges;
  s_version++;
  logf("preset %d \"%s\" saved from the stage %s", n, s_preset[n - 1].name, where);
}

// Every lit channel already at full output (call with fmux held). With nothing
// lit (Off), Lights + can still go up to 100 %: with a grand master that sets the
// brightness the next preset plays at.
static bool maxedLocked() {
  bool any = false;
  for (int i = 0; i < s_count; i++) {
    if (f_to[i] <= 0) continue;
    any = true;
    if (f_to[i] * s_master / 100.0f < 254.5f) return false;
  }
  return any || s_master >= 100;
}
bool atMax() {
  if (s_master >= MASTER_MAX) return true;
  portENTER_CRITICAL(&fmux); const bool m = f_engaged && maxedLocked(); portEXIT_CRITICAL(&fmux);
  return m;
}
bool manual() { return s_manual; }
void stageTouched() { s_stageChanges++; }
void markManual() { if (s_active) { s_manual = true; s_stageChanges++; } }

// atMaster: v is the level at master 100 %, so it comes on at the brightness now, like a preset.
void liveSet(int i, uint8_t v, bool atMaster) {
  if (i < 0 || i >= s_count || dmx::mode() == dmx::Mode::Console) return;
  const uint32_t now = millis();
  portENTER_CRITICAL(&fmux);
  if (f_fading) {                      // stop a running fade where it is
    bool busy = false; float at[CHANNELS];
    for (int k = 0; k < CHANNELS; k++) at[k] = fadeAt(k, now, busy);
    memcpy(f_to, at, sizeof(at));
    f_fading = false;
  }
  if (!f_engaged) { for (int k = 0; k < CHANNELS; k++) f_to[k] = k < s_count ? dmx::get(s_first + k) : 0; f_engaged = true; s_master = 100; m_now = 100; }
  m_ramping = false; m_now = s_master;
  if (m_now < 1 && !(atMaster && s_grand)) {   // at 0 %: nothing is lit, start again from 100 %
    for (int k = 0; k < CHANNELS; k++) f_to[k] = 0;
    s_master = 100; m_now = 100;
  }
  if (atMaster) { f_to[i] = v; v = capOut(i, v * m_now / 100.0f); }
  else f_to[i] = v * 100.0f / m_now;
  portEXIT_CRITICAL(&fmux);
  dmx::set(s_first + i, capOut(i, v)); s_stageChanges++;
  s_manual = true; s_held = false;
}

// A light's own key: on at full times the master, or off. With a grand master at 0 % nothing
// shows, so there it goes by what's set.
void channelToggle(int i) {
  if (i < 0 || i >= s_count) return;
  const bool on = s_grand && s_master == 0 && f_engaged ? f_to[i] > 0 : dmx::get(s_first + i) > 0;
  liveSet(i, on ? 0 : 255, true);
  if (on) checkOff();
}

int undoPreset() { return s_undoN; }
String undo(auth::Role role, const char *where) {
  const int n = s_undoN;
  if (!n) return "Nothing to undo.";
  if (!canEdit(n, role)) return "Only the admin can edit this preset.";
  {
    std::lock_guard<std::mutex> lk(mtx);
    s_preset[n - 1] = s_undoPrev;
    storeIn(n, s_undoIn);
    house::undo(n);
    store(n);
    s_undoN = 0;
  }
  logf("preset %d \"%s\": save undone %s", n, s_preset[n - 1].name, where);
  // It was blank before that save: the lights stay as they are. Else, on stage now: show the restored version.
  if (unused(n)) {
    if (playing(n)) {
      s_combo &= ~pbit(n); s_manual = true;
      if (s_active == n) for (s_active = COUNT; s_active > 0 && !(s_combo & pbit(s_active)); s_active--) {}
      rememberPreset(s_active ? s_active : 1, s_combo & (s_combo - 1) ? s_combo : 0);
    }
  }
  else if (playing(n) && dmx::mode() != dmx::Mode::Console) recallMask(s_combo, s_active, true);
  s_version++;
  return "";
}
// Settings > DMX: each preset scaled so its brightest channel is at 100 %, keeping
// its balance (house dimmers by the same factor). For a grand master, where the
// master sets the brightness. Returns how many presets changed.
int scaleToFull() {
  int changed = 0;
  {
    std::lock_guard<std::mutex> lk(mtx);
    for (int n = 2; n <= COUNT; n++) {
      Preset &p = s_preset[n - 1];
      uint16_t top = 0;
      for (int i = 0; i < s_count; i++) top = max(top, p.level[i]);
      if (!top || top == 255) continue;
      const float f = 255.0f / top;
      for (int i = 0; i < s_count; i++) p.level[i] = (uint16_t)min((long)LEVEL_MAX, lroundf(p.level[i] * f));
      store(n);
      house::scaleLook(n, f);
      changed++;
    }
    s_undoN = 0;                                        // an earlier save can't be undone over this
  }
  logf("presets scaled to 100 %% at their brightest: %d changed", changed);
  if (changed && s_combo && s_active && !s_held && dmx::mode() != dmx::Mode::Console) recallMask(s_combo, s_active, true);
  s_version++;
  return changed;
}

bool undoReady(int n) { return s_undoN == n && millis() - s_undoAt < 30000 && s_stageChanges == s_undoStage; }
bool undoByHold(int n) {
  if (!undoReady(n)) return false;
  return undo(auth::Role::Admin, "on the deck").isEmpty();
}

int master() { return s_master; }
bool grandMaster() { return s_grand; }
// Both Lights keys together: back to 100 %.
void masterReset() {
  if (dmx::mode() == dmx::Mode::Console || s_master == 100) return;
  portENTER_CRITICAL(&fmux);
  m_from = m_now; s_master = 100; m_start = millis(); m_ramping = true; s_stageChanges++;
  portEXIT_CRITICAL(&fmux);
  house::master(100);
  s_masterChangedAt = millis() | 1;
  logf("master back to 100%%");
}
int masterStepPct() { return s_masterStep; }
void masterStep(int dir) {
  if (dmx::mode() == dmx::Mode::Console) return;
  portENTER_CRITICAL(&fmux);
  int m = constrain(s_master + (dir > 0 ? s_masterStep : -s_masterStep), 0, MASTER_MAX);
  if (dir > 0 && maxedLocked()) m = s_master;          // everything already at full
  if (m != s_master) {
    s_stageChanges++;
    if (!f_engaged) {      // nothing recalled yet: take the stage as it is now as 100 %
      for (int i = 0; i < CHANNELS; i++) f_to[i] = i < s_count ? dmx::get(s_first + i) : 0;
      f_engaged = true;
    }
    m_from = m_now; s_master = m; m_start = millis(); m_ramping = true;
  }
  portEXIT_CRITICAL(&fmux);
  house::master(s_master);
  s_masterChangedAt = millis() | 1;
  logf("master %d%%", s_master);
}
int fadeMode() { return s_fadeMode; }
const char *fadeModeName() { return s_fadeMode == 0 ? "Fast" : s_fadeMode == 2 ? "Slow" : "Normal"; }
void cycleFadeMode() { s_fadeMode = (s_fadeMode + 1) % 3; logf("fade: %s", fadeModeName()); }
bool fading() { return f_fading; }
int  handbackMode() { return s_handback; }
bool held() { return s_held; }
int  blinks() { return s_blinks; }

String saveConsoleSettings(int handback, int blinks, int powerOn) {
  if (handback < 0 || handback > 2) return "Unknown hand-back choice.";
  if (blinks < 0 || blinks > 3) return "Blinks must be 0-3.";
  if (powerOn > 1) return "Unknown power-up choice.";
  if (powerOn >= 0 && powerOn != s_powerOn) { s_powerOn = powerOn; prefs.putInt("pwron", powerOn); }
  s_handback = handback; s_blinks = blinks;
  prefs.putInt("hback", handback); prefs.putInt("blinks", blinks);
  s_version++;
  return String();
}

int active() { return s_active; }
void setActive(int n) { if (n >= 1 && n <= COUNT) { s_active = n; s_combo = pbit(n); s_out = 0; s_manual = false; house::activate(n); } }
uint32_t combo() { return s_combo; }
uint32_t version() { return s_version; }

int      firstChannel()       { return s_first; }
int      channels()           { return s_count; }
String   channelName(int i)   { return (i >= 0 && i < CHANNELS) ? s_chName[i] : String(); }
uint16_t defaultFadeDs()      { return s_defaultFade; }
uint16_t fastDs()             { return s_fastDs; }
uint16_t slowDs()             { return s_slowDs; }

String saveSettings(int first, int count, const String names[CHANNELS], uint16_t defaultFadeDs) {
  if (count < 1 || count > CHANNELS) return "Channels must be 1-" + String(CHANNELS) + ".";
  if (first < 1 || first + count - 1 > dmx::UNIVERSE)
    return "First channel must be 1-" + String(dmx::UNIVERSE - count + 1) + " with " + String(count) + " channels.";
  if (defaultFadeDs > 600) return "Default fade can be up to 60 s.";
  String joined;
  for (int i = 0; i < CHANNELS; i++) {
    String nm = names[i]; nm.trim(); nm.replace("\n", " ");
    if (nm.length() > CHNAME_MAX) return "Channel names can be up to " + String(CHNAME_MAX) + " characters.";
    if (i) joined += '\n';
    joined += nm;
  }
  std::lock_guard<std::mutex> lk(mtx);
  const int oldFirst = s_first, oldCount = s_count;
  s_first = first; s_count = count;
  s_defaultFade = defaultFadeDs;
  if (first != oldFirst || count != oldCount) {
    // Presets are stored per position (1-48), not per DMX channel, so they now
    // play on the new channels. Clear the old ones that are no longer ours,
    // and put the current look on the new ones right away.
    for (int ch = oldFirst; ch < oldFirst + oldCount; ch++)
      if (ch < first || ch >= first + count) dmx::set(ch, 0);
    portENTER_CRITICAL(&fmux);
    if (f_engaged) { m_from = m_now; m_start = millis(); m_ramping = true; }   // makes the next frame write
    portEXIT_CRITICAL(&fmux);
  }
  int from = 0;
  for (int i = 0; i < CHANNELS; i++) {
    int nl = joined.indexOf('\n', from);
    s_chName[i] = joined.substring(from, nl < 0 ? joined.length() : nl);
    from = nl < 0 ? joined.length() : nl + 1;
  }
  prefs.putInt("first", s_first);
  prefs.putInt("chcount", s_count);
  prefs.putUShort("fade", s_defaultFade);
  prefs.putString("chnames", joined);
  s_version++;
  logf("DMX settings saved: channels %d-%d, default fade %.1f s", s_first, s_first + s_count - 1, s_defaultFade / 10.0);
  return String();
}

String saveFadeSettings(uint16_t fastDs, uint16_t slowDs, int masterStep, int grand) {
  if (fastDs > 600 || slowDs > 600) return "Fade times can be up to 60 s.";
  if (masterStep < 1 || masterStep > 50) return "Master step must be 1-50 %.";
  s_fastDs = fastDs; s_slowDs = slowDs; s_masterStep = masterStep;
  if (grand >= 0 && (bool)grand != s_grand) { s_grand = grand; prefs.putBool("mgrand", s_grand);
    logf("Lights -/+ %s", s_grand ? "stays across presets (grand master)" : "resets at each preset");
    // What's playing switches to the new rule (full levels or its own).
    if (s_combo && s_active && !s_held && dmx::mode() != dmx::Mode::Console) recallMask(s_combo, s_active, true); }
  prefs.putUShort("fast", fastDs); prefs.putUShort("slow", slowDs); prefs.putInt("mstep", masterStep);
  s_version++;
  return String();
}

template <typename T> static String levelsJson(const T *lv) {    // channels in use only
  String j = "[";
  for (int i = 0; i < s_count; i++) { if (i) j += ','; j += String(lv[i]); }
  return j + "]";
}

String saveLimits(const uint8_t pct[CHANNELS]) {
  for (int i = 0; i < CHANNELS; i++) if (pct[i] < 10 || pct[i] > 100) return "Maximums must be 10-100 %.";
  memcpy(s_maxPct, pct, sizeof(s_maxPct));
  prefs.putBytes("chmax", s_maxPct, sizeof(s_maxPct));
  // Apply to what's on stage now, not just the next fade.
  portENTER_CRITICAL(&fmux); const bool eng = f_engaged; float lv[CHANNELS]; memcpy(lv, f_to, sizeof(lv)); const float m = m_now; const bool fading = f_fading; portEXIT_CRITICAL(&fmux);
  if (eng && !fading && dmx::mode() != dmx::Mode::Console)
    for (int i = 0; i < s_count; i++) dmx::set(s_first + i, capOut(i, lv[i] * m / 100.0f));
  s_version++;
  logf("channel maximums saved");
  return "";
}
int maxPct(int i) { return (i >= 0 && i < CHANNELS) ? s_maxPct[i] : 100; }
String limitsJson() {
  String j = "[";
  for (int i = 0; i < CHANNELS; i++) { if (i) j += ","; j += String(s_maxPct[i]); }
  return j + "]";
}

String settingsJson() {
  String j = "{\"first\":" + String(s_first) + ",\"fade\":" + String(s_defaultFade / 10.0, 1);
  j += ",\"fast\":" + String(s_fastDs / 10.0, 1) + ",\"slow\":" + String(s_slowDs / 10.0, 1);
  j += ",\"mstep\":" + String(s_masterStep) + ",\"mgrand\":" + String(s_grand ? 1 : 0) + ",\"hback\":" + String(s_handback) + ",\"pwron\":" + String(s_powerOn);
  j += ",\"blinks\":" + String(s_blinks) + ",\"count\":" + String(s_count) + ",\"maxCount\":" + String(CHANNELS);
  j += ",\"max\":" + limitsJson() + ",\"names\":[";
  for (int i = 0; i < CHANNELS; i++) { if (i) j += ','; j += "\"" + net::jsonEscape(s_chName[i]) + "\""; }
  return j + "]}";
}

// What's on stage before the output cap (levels x brightness, up to 1020).
String rawJson() {
  uint16_t r[CHANNELS];
  portENTER_CRITICAL(&fmux);
  for (int i = 0; i < s_count; i++) r[i] = f_engaged ? (uint16_t)min((long)LEVEL_MAX, lroundf(f_to[i] * m_now / 100.0f)) : dmx::get(s_first + i);
  portEXIT_CRITICAL(&fmux);
  return levelsJson(r);
}

// The presets JSON in pieces, so a page load never holds all of it (about 15-20 KB)
// in memory at once: part 0 is everything up to the list, parts 1..COUNT one preset
// each, part COUNT + 1 closes the list (the caller closes the object). Returns false
// past the end.
bool jsonPart(auth::Role role, int part, String &out) {
  if (part == 0) {
    out = json(role, false);
    return true;
  }
  if (part > COUNT + 1) return false;
  if (part == COUNT + 1) { out = "]"; return true; }
  const int n = part;
  const Preset &s = s_preset[n - 1];
  out.reserve(s_count * 4 + 400);
  out = n > 1 ? "," : "";
  out += "{\"n\":" + String(n) + ",\"name\":\"" + net::jsonEscape(s.name) + "\"";
  out += ",\"levels\":" + levelsJson(s.level);
  out += ",\"fade\":" + (s.fadeDs == FADE_DEFAULT ? String("null") : String(s.fadeDs / 10.0, 1));
  out += ",\"op\":" + String(s.operatorEdit ? "true" : "false") + ",\"zone\":" + String(isZone(n) ? "true" : "false");
  if (unused(n)) out += ",\"free\":true";
  out += ",\"edit\":" + String(canEdit(n, role) ? "true" : "false") + ",\"house\":" + house::lookJson(n) +
         (n == 1 && role == auth::Role::Admin && house::any() ? ",\"hedit\":true" : "") + "}";
  return true;
}

String json(auth::Role role, bool withPresets) {
  uint8_t stage[CHANNELS];
  const bool con = dmx::mode() == dmx::Mode::Console;     // console: its levels are what's on stage
  for (int i = 0; i < s_count; i++) stage[i] = con ? dmx::inputLevel(s_first + i) : dmx::get(s_first + i);
  String j = "{\"role\":\"" + String(role == auth::Role::Admin ? "admin" : role == auth::Role::User ? "operator" : "none") + "\"";
  j += ",\"output\":" + String(dmx::output() ? "true" : "false");
  j += ",\"forced\":" + String(dmx::forcedOff() ? "true" : "false");
  j += ",\"active\":" + String(s_active) + ",\"combo\":" + String(s_combo) + ",\"sv\":" + String(s_version);
  j += ",\"master\":" + String(s_master) + ",\"fmode\":\"" + fadeModeName() + "\"";
  j += ",\"mode\":\"" + String(dmx::modeName()) + "\",\"held\":" + String(s_held ? "true" : "false");
  j += ",\"hb\":" + String(dmx::handbacks());
  j += ",\"settings\":" + settingsJson();
  j += ",\"undo\":" + String(s_undoN);
  j += ",\"stage\":" + levelsJson(stage) + ",\"raw\":" + rawJson() + ",\"manual\":" + String(s_manual ? "true" : "false");
  j += ",\"presets\":[";
  if (!withPresets) return j;
  for (int n = 1; n <= COUNT; n++) {
    const Preset &s = s_preset[n - 1];
    if (n > 1) j += ',';
    j += "{\"n\":" + String(n) + ",\"name\":\"" + net::jsonEscape(s.name) + "\"";
    j += ",\"levels\":" + levelsJson(s.level);
    j += ",\"fade\":" + (s.fadeDs == FADE_DEFAULT ? String("null") : String(s.fadeDs / 10.0, 1));
    j += ",\"op\":" + String(s.operatorEdit ? "true" : "false") + ",\"zone\":" + String(isZone(n) ? "true" : "false");
    j += ",\"edit\":" + String(canEdit(n, role) ? "true" : "false") + ",\"house\":" + house::lookJson(n) +
         (n == 1 && role == auth::Role::Admin && house::any() ? ",\"hedit\":true" : "") + "}";
  }
  return j + "]}";
}

}  // namespace presets
