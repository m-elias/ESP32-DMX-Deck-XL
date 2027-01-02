// ESP32-DMX-Deck-XL — house lights over MQTT (see house.h)
// SPDX-License-Identifier: GPL-3.0-or-later
#include "house.h"
#include "memwatch.h"
#include "src/webui/webui.h"
#include "src/webui/eth.h"
#include "src/webui/net.h"            // jsonEscape
#include "presets.h"
#include <Preferences.h>
#include <PicoMQTT.h>
#include <WiFi.h>
#include "kasa.h"
#include <mutex>
#include <map>

namespace house {

static Preferences prefs;
static std::mutex  mtx;                 // everything below; MQTT itself only from loop()
static bool   s_begun = false;
static bool   s_on = false;             // broker enabled
static String s_user, s_pass;
static Dev    s_dev[LIGHTS];
static uint8_t s_key[LIGHTS];            // deck key 1-24, 0 = none (stored by itself: older firmware can still read s_dev)
constexpr uint8_t KEY_UNSET = 255, KEY_NEW = 254;
static volatile uint32_t s_houseKeys = HOUSE_KEYS_DEFAULT;   // bit k-1: deck key k is for house lights
static Look   s_look[presets::COUNT];
static Look   s_undoLook;
static int    s_undoN = 0;
static uint32_t s_undoAt = 0;

// Live state, as the lights report it.
struct Live {
  bool     online = false;
  bool     on = false;
  uint8_t  level = 0;                   // dimmers: last brightness reported
  String   client;                      // MQTT client id it connected with
};
static Live s_live[LIGHTS];
// Demo (Settings, bit = slot): the light acts as connected and keeps its state here, but nothing is
// sent to the real one. What the real one reports meanwhile goes to s_real, for when Demo is off again.
static volatile uint32_t s_demo = 0;
static Live s_real[LIGHTS];
static inline bool demo(int s) { return s_demo >> s & 1; }
static inline Live &real(int s) { return demo(s) ? s_real[s] : s_live[s]; }
// Queued commands (newest wins), sent from loop().
struct Want { bool pending = false; bool on = false; uint8_t level = 0; uint16_t transDs = 0; };
static Want s_want[LIGHTS];
// Dimmer fades are run here: ESPHome only takes whole seconds for "transition",
// so the deck steps the level itself (FADE_STEP_MS apart) to match the DMX fade.
static uint16_t s_stepMs = 200;          // Settings: time between dimmer updates (100-1000 ms)
struct Fade { bool active = false; uint8_t from = 0, to = 0; uint32_t start = 0, dur = 0, last = 0; };
static Fade s_fade[LIGHTS];
// Dimmers the active preset turned on: their level at master 100 %.
static int     s_activeLook = 0;
static bool    s_scaled[LIGHTS];
static bool    s_ctrl[LIGHTS];      // the playing preset(s) set this light (not Leave)
static float   s_base[LIGHTS];
static int     s_master = 100;
// Changed with its key + Lights -/+: the level (at master 100 %) from before that; 0 = not changed.
static float   s_was[LIGHTS];
static uint16_t atFull(int level) { return (uint16_t)constrain(lroundf(s_master > 0 ? level * 100.0f / s_master : level), 1L, (long)LOOK_MAX); }
// Pinned (deck: hold the light's key 2 s): recalling a preset, Off included, leaves it as it
// is, and saving a preset keeps what it has for it. Its own key, "House off", Lights -/+ and the
// page still work it. Not stored: a restart clears the pins.
static bool    s_pin[LIGHTS];
constexpr int KEY_ON_MIN = 26;       // the deck key turns a dimmer on at 10 % or more, so it's seen to work

static void logf(const char *fmt, ...) {
  char buf[160];
  va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
  Serial.printf("[%7.1fs] house: %s\r\n", millis() / 1000.0, buf);
}

static const char *typeName(uint8_t t) { return t == Dimmer ? "dimmer" : t == Switch ? "switch" : t == Kasa ? "kasa" : ""; }
static inline bool onOff(uint8_t t) { return t == Switch || t == Kasa; }   // on/off only
// Kasa: hash of the TP-Link login (never the password itself).
static uint8_t s_kasaAuth[32];
static String  s_kip[LIGHTS];         // Kasa switches entered by MAC: the IP discovery found
static bool    s_kasaSet = false;
static String  s_kasaUser;            // the TP-Link email (shown in Settings)
static String base(int s) {
  return String(s_dev[s].node) + (s_dev[s].type == Dimmer ? "/light/dimmer/" : "/switch/switch/");
}

// Dimmers: the deck's levels (fader 1-255) spread over minLevel..255 on the dimmer.
static uint8_t toDevice(int s, int v) {
  const int m = s_dev[s].minLevel;
  if (v <= 0) return 0;
  if (!m) return (uint8_t)min(v, 255);
  return (uint8_t)(m + (long)(min(v, 255) - 1) * (255 - m) / 254);
}
static uint8_t fromDevice(int s, int d) {
  const int m = s_dev[s].minLevel;
  if (d <= 0) return 0;
  if (!m) return (uint8_t)min(d, 255);
  if (d <= m) return 1;
  return (uint8_t)min(255L, 1 + (long)(d - m) * 254 / (255 - m));
}

// ---- the broker ----
class Broker : public PicoMQTT::Server {
 public:
  using PicoMQTT::Server::Server;
  void relist() {                              // the list changed: which lights are connected already (mtx held)
    for (const auto &c : conns) {
      const int s = c.second > 0 ? slotForClient(c.first.c_str()) : -1;
      if (s >= 0 && !real(s).online) { real(s).online = true; real(s).client = c.first; }
    }
  }
 protected:
  PicoMQTT::ConnectReturnCode auth(const char *id, const char *user, const char *pass) override {
    std::lock_guard<std::mutex> lk(mtx);
    if (s_pass.isEmpty() || !user || !pass || s_user != user || s_pass != pass) {
      logf("refused %s: wrong login", id);
      return PicoMQTT::CRC_BAD_USERNAME_OR_PASSWORD;
    }
    return PicoMQTT::CRC_ACCEPTED;
  }
  // ESPHome connects as "<node>-<12 hex digits of its MAC>" unless set otherwise.
  static int slotForClient(const char *id) {
    const size_t n = strlen(id);
    for (int s = 0; s < LIGHTS; s++) {
      if (!s_dev[s].type || s_dev[s].type == Kasa || !s_dev[s].node[0]) continue;
      const size_t k = strlen(s_dev[s].node);
      if (n == k && !strcmp(id, s_dev[s].node)) return s;
      if (n == k + 13 && !strncmp(id, s_dev[s].node, k) && id[k] == '-') return s;
    }
    return -1;
  }
  std::map<String, int> conns;                 // open connections per client ID
  void on_connected(const char *id) override {
    std::lock_guard<std::mutex> lk(mtx);
    ++conns[id];
    const int s = slotForClient(id);
    if (s >= 0) { real(s).online = true; real(s).client = id; logf("%s connected", s_dev[s].name); }
    else logf("%s connected (not in the list)", id);
  }
  void on_disconnected(const char *id) override {
    std::lock_guard<std::mutex> lk(mtx);
    // A light that restarts reconnects with the same ID before the broker
    // notices its old connection is gone; only the last one closing counts.
    auto c = conns.find(id);
    if (c != conns.end() && --c->second > 0) return;
    if (c != conns.end()) conns.erase(c);
    for (int s = 0; s < LIGHTS; s++)
      if (real(s).online && real(s).client == id) { real(s).online = false; logf("%s offline", s_dev[s].name); }
  }
};
static Broker *s_broker = nullptr;

// "<node>/..." -> slot
static int slotForTopic(const char *topic, const char **rest) {
  for (int s = 0; s < LIGHTS; s++) {
    if (!s_dev[s].type || s_dev[s].type == Kasa || !s_dev[s].node[0]) continue;
    const size_t k = strlen(s_dev[s].node);
    if (!strncmp(topic, s_dev[s].node, k) && topic[k] == '/') { *rest = topic + k + 1; return s; }
  }
  return -1;
}

// What the deck last told each light, to notice a change made at the light itself
// (wall switch, Kasa app, ESPHome page) while a preset that sets it is playing.
static constexpr uint32_t SETTLE_MS = 3000;   // reports this soon after a command can be old news
static bool     s_cmdKnown[LIGHTS];
static bool     s_cmdOn[LIGHTS];
static uint8_t  s_cmdLevel[LIGHTS];
static uint32_t s_cmdAt[LIGHTS];
static void commanded(int s, bool on, uint8_t level) {
  s_cmdKnown[s] = true; s_cmdOn[s] = on; s_cmdLevel[s] = level; s_cmdAt[s] = millis();
}
// After a light reports its state (mtx held).
static void checkHand(int s) {
  if (demo(s)) return;
  if ((!s_ctrl[s] && !s_scaled[s]) || !s_cmdKnown[s] || s_fade[s].active || s_want[s].pending) return;
  if (millis() - s_cmdAt[s] < SETTLE_MS) return;
  const Live &l = s_live[s];
  const bool dim = s_dev[s].type == Dimmer;
  if (l.on == s_cmdOn[s] && !(dim && l.on && abs((int)l.level - (int)s_cmdLevel[s]) > 4)) return;
  commanded(s, l.on, l.level);                 // the new state is the one to compare with now
  if (dim && s_scaled[s])                       // Lights -/+ and saving start from it
    s_base[s] = l.on ? (s_master > 0 ? l.level * 100.0f / s_master : l.level) : 0;
  presets::stageTouched();
  if (!s_ctrl[s]) return;                       // not the preset's: nothing was changed in it
  logf("%s changed at the light (%s)", s_dev[s].name, l.on ? (dim ? (String(lroundf(l.level / 2.55f)) + " %").c_str() : "on") : "off");
  presets::markManual();
}

static void onMessage(char *topic, char *payload) {
  std::lock_guard<std::mutex> lk(mtx);
  const char *rest;
  const int s = slotForTopic(topic, &rest);
  if (s < 0) return;
  Live &l = real(s);
  if (!strcmp(rest, "status")) { l.online = !strcmp(payload, "online"); return; }
  if (s_dev[s].type == Dimmer && !strcmp(rest, "light/dimmer/state")) {
    // {"state":"ON","brightness":178,...}
    l.online = true;
    l.on = strstr(payload, "\"state\":\"ON\"") != nullptr;
    const char *b = strstr(payload, "\"brightness\":");
    if (b) l.level = fromDevice(s, constrain(atoi(b + 13), 0, 255));
  } else if (s_dev[s].type == Switch && !strcmp(rest, "switch/switch/state")) {
    l.online = true;
    l.on = !strcmp(payload, "ON");
  } else return;
  checkHand(s);
}

// ---- storage ----
struct DevV1 { char name[LABEL_MAX + 1]; char node[NODE_MAX + 1]; uint8_t type; uint8_t order; };
static void loadDevs() {
  memset(s_dev, 0, sizeof(s_dev));
  const size_t len = prefs.getBytesLength("devs");
  if (len == sizeof(s_dev)) prefs.getBytes("devs", s_dev, sizeof(s_dev));
  else if (len == sizeof(DevV1) * LIGHTS) {           // saved before the lowest level existed
    DevV1 old[LIGHTS]; prefs.getBytes("devs", old, sizeof(old));
    for (int s = 0; s < LIGHTS; s++) memcpy(&s_dev[s], &old[s], sizeof(DevV1));
  }
  for (Dev &d : s_dev) { d.name[LABEL_MAX] = 0; d.node[NODE_MAX] = 0; if (d.type > Kasa) d.type = None; }
}
// Lights without a key. KEY_UNSET (saved before keys could be chosen): switches on the first free
// house keys in page order, the dimmers together on the last one, as it used to be fixed.
// KEY_NEW (just added in Settings): the first free house key.
static int ordered(int out[LIGHTS]);
static void fillKeys() {
  int o[LIGHTS]; const int n = ordered(o);
  int last = 0;
  for (int f = 1; f <= DECK_KEYS; f++) if (isHouseKey(f)) last = f;
  bool taken[DECK_KEYS + 1] = {false};
  for (int k = 0; k < n; k++) {
    uint8_t &key = s_key[o[k]];
    if (key == KEY_UNSET && s_dev[o[k]].type == Dimmer) key = last;
    if (key <= DECK_KEYS) taken[key] = true;
  }
  for (int k = 0; k < n; k++) {
    uint8_t &key = s_key[o[k]];
    if (key <= DECK_KEYS) continue;
    key = 0;
    for (int f = 1; f <= DECK_KEYS && !key; f++) if (isHouseKey(f) && !taken[f]) { key = f; taken[f] = true; }
  }
}
// A look as stored ("p1"..): levels up to full, as before v0.16.0-15, so an older firmware still reads
// it. Levels past full are in "q1".. too.
struct LookV1 { uint8_t mode[LIGHTS]; uint8_t level[LIGHTS]; };
static void loadLooks() {
  memset(s_look, 0, sizeof(s_look));
  for (int n = 1; n <= presets::COUNT; n++) {
    char key[4]; snprintf(key, sizeof(key), "p%d", n);
    Look &l = s_look[n - 1]; LookV1 o;
    if (prefs.getBytesLength(key) != sizeof(o) || !prefs.getBytes(key, &o, sizeof(o))) continue;
    memcpy(l.mode, o.mode, sizeof(l.mode));
    for (int s = 0; s < LIGHTS; s++) l.level[s] = o.level[s];
    key[0] = 'q';                                           // the levels past full, if they're still this look's
    uint16_t q[LIGHTS];
    if (!prefs.isKey(key) || prefs.getBytesLength(key) != sizeof(q) || !prefs.getBytes(key, q, sizeof(q))) continue;
    for (int s = 0; s < LIGHTS; s++) if (o.level[s] == 255 && q[s] > 255) l.level[s] = min<uint16_t>(q[s], LOOK_MAX);
  }
}
static void storeLook(int n) {
  char key[4]; snprintf(key, sizeof(key), "p%d", n);
  const Look &l = s_look[n - 1]; LookV1 o; bool past = false;
  memcpy(o.mode, l.mode, sizeof(o.mode));
  for (int s = 0; s < LIGHTS; s++) { o.level[s] = (uint8_t)min<uint16_t>(l.level[s], 255); past |= l.level[s] > 255; }
  prefs.putBytes(key, &o, sizeof(o));
  key[0] = 'q';
  if (past) prefs.putBytes(key, l.level, sizeof(l.level));
  else if (prefs.isKey(key)) prefs.remove(key);
}

static void loopOnce();
// The broker and the dimmer fades run in their own task, so nothing else in loop()
// can delay a fade step (and a slow light can't hold up loop()).
static void task(void *) {
  for (;;) {
    if (!s_broker && s_on) {
      s_broker = new Broker(1883);
      s_broker->socket_timeout_millis = 1000;
      s_broker->subscribe("#", onMessage);
      s_broker->begin();
      logf("MQTT broker on port 1883");
    }
    if (s_broker) loopOnce();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// ---- Kasa switches: their own task (HTTP calls block for up to ~1.5 s) ----
static kasa::Conn s_kconn[LIGHTS];
static uint8_t    s_kfail[LIGHTS];
constexpr uint32_t DISCOVER_EVERY_MS = 5 * 60000UL, DISCOVER_RETRY_MS = 30000;

static void kasaDiscover() {
  kasa::Found f[LIGHTS];
  const int n = kasa::discover(f, LIGHTS, 1500);
  std::lock_guard<std::mutex> lk(mtx);
  for (int i = 0; i < n; i++) {
    bool ours = false;
    for (int s = 0; s < LIGHTS; s++) {
      if (s_dev[s].type != Kasa || f[i].mac != s_dev[s].node) continue;
      ours = true;
      if (s_kip[s] != f[i].ip) logf("%s found at %s (%s)", s_dev[s].name, f[i].ip.c_str(), f[i].model.c_str());
      s_kip[s] = f[i].ip;
    }
    if (!ours) logf("Kasa %s at %s (%s) answered; not in the list", f[i].mac.c_str(), f[i].ip.c_str(), f[i].model.c_str());
  }
  if (!n) logf("Kasa discovery: no switch answered");
}
// Each switch is asked its state this often (commands go out at once). Each check is a
// new connection and about 10 KB of memory for a moment on a board without extra memory,
// so with several switches the checks are spread out evenly, never back to back.
constexpr uint32_t KASA_POLL_MS = 5000;
constexpr uint32_t KASA_GAP_MS  = 300;       // at least this between two checks

static void kasaTask(void *) {
  uint32_t lastPoll[LIGHTS] = {0};
  uint32_t lastDiscover = 0, lastCheck = 0; bool discovered = false;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(50));
    if (!s_on || !s_kasaSet || !(eth::hasIp() || WiFi.isConnected())) continue;
    // Find switches entered by MAC: at start, every 5 min, and every 30 s while one is
    // missing or not answering.
    {
      bool anyMac = false, missing = false;
      {
        std::lock_guard<std::mutex> lk(mtx);
        for (int s = 0; s < LIGHTS; s++)
          if (s_dev[s].type == Kasa && !demo(s) && kasa::normMac(s_dev[s].node).length()) {
            anyMac = true;
            missing |= s_kip[s].isEmpty() || !s_live[s].online;
          }
      }
      const uint32_t since = millis() - lastDiscover;
      if (anyMac && (!discovered || since >= DISCOVER_EVERY_MS || (missing && since >= DISCOVER_RETRY_MS))) {
        kasaDiscover();
        lastDiscover = millis(); discovered = true;
      }
    }
    // Pick one job: a queued command first, else the switch that was polled longest ago.
    int slot = -1; bool cmd = false, wantOn = false;
    uint8_t auth[32]; String host;
    {
      std::lock_guard<std::mutex> lk(mtx);
      memcpy(auth, s_kasaAuth, 32);
      uint32_t oldest = 0; int n = 0;
      for (int s = 0; s < LIGHTS; s++) if (s_dev[s].type == Kasa && !demo(s)) n++;
      // Spread: with n switches, one check every KASA_POLL_MS / n (at least KASA_GAP_MS).
      const bool checkDue = millis() - lastCheck >= max(KASA_GAP_MS, n ? KASA_POLL_MS / n : KASA_POLL_MS);
      for (int s = 0; s < LIGHTS; s++) {
        if (s_dev[s].type != Kasa || demo(s)) continue;
        if (s_want[s].pending) { slot = s; cmd = true; wantOn = s_want[s].on; s_want[s].pending = false; break; }
        const uint32_t age = millis() - lastPoll[s];
        if (checkDue && age >= KASA_POLL_MS && age >= oldest) { oldest = age; slot = s; }
      }
      if (slot >= 0) {
        host = s_dev[slot].node;
        if (kasa::normMac(host).length()) host = s_kip[slot];     // entered by MAC: where it was found
      }
    }
    if (slot < 0) continue;
    if (host.isEmpty()) {                                         // not found yet
      lastPoll[slot] = millis();
      std::lock_guard<std::mutex> lk(mtx);
      if (!demo(slot) && s_live[slot].online) { s_live[slot].online = false; logf("%s offline (not found on the network)", s_dev[slot].name); }
      continue;
    }
    if (!cmd) lastCheck = millis();
    kasa::Conn &c = s_kconn[slot];
    if (c.host != host) { c = kasa::Conn(); c.host = host; }
    String err; bool ok, on = wantOn;
    memwatch::mark(memwatch::Kasa);
    const uint32_t lowBefore = webui::memLowest(), t0 = millis();
    if (cmd) ok = kasa::setOn(c, auth, wantOn, err);
    else ok = kasa::getOn(c, auth, on, err);
    memwatch::after(memwatch::Kasa, lowBefore, t0);
    lastPoll[slot] = millis();
    std::lock_guard<std::mutex> lk(mtx);
    if (s_dev[slot].type != Kasa || demo(slot)) continue;                              // list changed meanwhile
    Live &l = s_live[slot];
    if (ok) {
      if (!l.online) logf("%s connected (Kasa %s)", s_dev[slot].name, host.c_str());
      s_kfail[slot] = 0; l.online = true; l.on = on;
      if (!cmd) checkHand(slot);
    } else if (++s_kfail[slot] >= 2 && l.online) {       // one miss can be Wi-Fi; two = offline
      l.online = false;
      logf("%s offline (Kasa %s: %s)", s_dev[slot].name, host.c_str(), err.c_str());
    } else if (!l.online && s_kfail[slot] == 2) logf("%s: %s", s_dev[slot].name, err.c_str());
  }
}

void begin() {
  prefs.begin("house", false);
  s_on = prefs.getBool("on", false);
  s_user = prefs.getString("user", "house");
  s_pass = prefs.getString("pass", "");
  s_stepMs = constrain(prefs.getUShort("step", 200), 100, 1000);
  s_kasaSet = prefs.getBytesLength("kauth") == 32 && prefs.getBytes("kauth", s_kasaAuth, 32) == 32;
  s_kasaUser = prefs.getString("kuser", "");
  loadDevs();
  s_houseKeys = prefs.getUInt("hkeys", HOUSE_KEYS_DEFAULT) & HOUSE_KEYS_ALL;
  memset(s_key, KEY_UNSET, sizeof(s_key));
  if (prefs.getBytesLength("dkeys") == sizeof(s_key)) prefs.getBytes("dkeys", s_key, sizeof(s_key));
  fillKeys();
  s_demo = prefs.getUInt("demo", 0);
  for (int s = 0; s < LIGHTS; s++) if (s_dev[s].type && demo(s)) s_live[s].online = true;
  loadLooks();
  int n = 0; for (const Dev &d : s_dev) n += d.type != None;
  logf("%d light%s, broker %s", n, n == 1 ? "" : "s", s_on ? "on" : "off");
  s_begun = true;
  xTaskCreatePinnedToCore(task, "house", 6144, nullptr, 1, nullptr, 1);
  xTaskCreatePinnedToCore(kasaTask, "kasa", 8192, nullptr, 1, nullptr, 1);
}

// ---- sending ----
static void send(int s, const Want &w) {
  const String t = base(s) + "command";
  memwatch::mark(memwatch::Mqtt);
  if (s_dev[s].type == Switch) { s_broker->publish(t, String(w.on ? "ON" : "OFF")); return; }
  String j;
  if (!w.on || !w.level) j = "{\"state\":\"OFF\"";
  else j = "{\"state\":\"ON\",\"brightness\":" + String(max<int>(1, toDevice(s, w.level)));
  s_broker->publish(t, j + ",\"transition\":0}");
}

void loop() {}

// A firmware update writes to flash, which stalls this task for a few hundred ms at a
// time: expected then, so not logged (it filled the log during every update).
static volatile bool s_updating = false;
void setUpdating(bool on) { s_updating = on; }

static void loopOnce() {
  static uint32_t lastLoop = 0;
  const uint32_t t0 = millis();
  if (lastLoop && t0 - lastLoop > 300 && !s_updating) logf("house task held up for %lu ms", (unsigned long)(t0 - lastLoop));
  s_broker->loop();
  const uint32_t t1 = millis();
  if (t1 - t0 > 300 && !s_updating) logf("broker busy for %lu ms", (unsigned long)(t1 - t0));
  lastLoop = t1;
  Want todo[LIGHTS]; bool any = false;
  {
    std::lock_guard<std::mutex> lk(mtx);
    const uint32_t now = millis();
    for (int s = 0; s < LIGHTS; s++) {
      Fade &f = s_fade[s];
      if (f.active && !s_want[s].pending && now - f.last >= s_stepMs) {
        const uint32_t el = now - f.start;
        const bool done = el >= f.dur;
        const int lv = done ? f.to : f.from + ((int)f.to - f.from) * (int)el / (int)f.dur;
        f.last = now; s_cmdAt[s] = now;
        if (done) f.active = false;
        s_want[s].pending = true; s_want[s].level = (uint8_t)lv;
        s_want[s].on = lv > 0 || !done;                 // stays on until the fade down ends
        if (!done && lv == 0) s_want[s].level = 1;
      }
      if (demo(s)) {                                    // done here: this is the light's state now
        if (s_want[s].pending) {
          s_want[s].pending = false; s_live[s].on = s_want[s].on;
          if (s_dev[s].type == Dimmer && s_want[s].on) s_live[s].level = s_want[s].level;
        }
        todo[s].pending = false; continue;
      }
      if (s_dev[s].type == Kasa) { todo[s].pending = false; continue; }   // the Kasa task sends these
      todo[s] = s_want[s];
      if (s_want[s].pending) { s_want[s].pending = false; any = true; }
    }
  }
  if (!any) return;
  for (int s = 0; s < LIGHTS; s++) if (todo[s].pending) send(s, todo[s]);
}

// Queue a command for a connected light (mtx held). A light that isn't
// connected is skipped: a stale command arriving later would surprise people.
static void want(int s, bool on, int level, uint16_t transDs) {
  if (!s_on || !s_dev[s].type) return;
  if (!s_live[s].online) { s_cmdKnown[s] = false; return; }
  s_fade[s].active = false;
  if (s_dev[s].type == Dimmer && transDs > 0) {            // faded from loop()
    const int to = on ? constrain(level, 0, 255) : 0;
    const int from = s_live[s].on ? s_live[s].level : 0;
    if (from != to) {
      Fade &f = s_fade[s];
      f.active = true; f.from = from; f.to = to; f.start = millis(); f.dur = transDs * 100UL; f.last = 0;
      commanded(s, to > 0, (uint8_t)to);
      return;                                   // the page follows what the dimmer reports
    }
  }
  Want &w = s_want[s];
  w.pending = true; w.on = on && (onOff(s_dev[s].type) || level > 0);
  w.level = (uint8_t)constrain(level, 0, 255); w.transDs = transDs;
  // Show it straight away; the light's own report follows.
  s_live[s].on = w.on; if (s_dev[s].type == Dimmer && w.on) s_live[s].level = w.level;
  commanded(s, w.on, w.level);
}

int stepMs() { return s_stepMs; }

bool enabled() { return s_on; }

bool any() {
  std::lock_guard<std::mutex> lk(mtx);
  for (const Dev &d : s_dev) if (d.type) return true;
  return false;
}

// Slots in page order.
static int ordered(int out[LIGHTS]) {
  int n = 0;
  for (int s = 0; s < LIGHTS; s++) if (s_dev[s].type) out[n++] = s;
  std::sort(out, out + n, [](int a, int b) { return s_dev[a].order < s_dev[b].order; });
  return n;
}

String devicesJson() {
  std::lock_guard<std::mutex> lk(mtx);
  int o[LIGHTS]; const int n = ordered(o);
  String j = "[";
  for (int i = 0; i < n; i++) {
    const int s = o[i];
    if (i) j += ',';
    j += "{\"s\":" + String(s) + ",\"name\":\"" + net::jsonEscape(s_dev[s].name) + "\",\"node\":\"" +
         net::jsonEscape(s_dev[s].node) + "\",\"type\":\"" + typeName(s_dev[s].type) + "\",\"min\":" + String(s_dev[s].minLevel) + ",\"key\":" + String(s_key[s]) + (demo(s) ? ",\"demo\":true" : "") +
         (s_dev[s].type == Kasa && s_kip[s].length() ? ",\"at\":\"" + s_kip[s] + "\"" : String("")) + "}";
  }
  return j + "]";
}

String stateJson() {
  std::lock_guard<std::mutex> lk(mtx);
  int o[LIGHTS]; const int n = ordered(o);
  String j = "[";
  for (int i = 0; i < n; i++) {
    const int s = o[i];
    if (i) j += ',';
    const Live &l = s_live[s];
    j += "[" + String(s) + "," + (l.online ? "1" : "0") + "," + (l.on ? "1" : "0") + "," + String(l.level) + "]";
  }
  return j + "]";
}

void set(int slot, int value) {
  if (slot < 0 || slot >= LIGHTS) return;
  std::lock_guard<std::mutex> lk(mtx);
  if (!s_dev[slot].type) return;
  want(slot, value > 0, value, 0);
  presets::stageTouched();
  s_was[slot] = 0;
  // Changing a light the playing preset sets: the preset key shows it was changed by hand.
  if (s_ctrl[slot]) presets::markManual();
  // A dimmer the preset is scaling: this is its new level at the current master.
  if (s_dev[slot].type == Dimmer && s_scaled[slot])
    s_base[slot] = s_master > 0 ? value * 100.0f / s_master : value;
}

// ---- the deck's house row ----
bool isHouseKey(int key) { return key >= 1 && key <= DECK_KEYS && (s_houseKeys >> (key - 1) & 1); }
uint32_t houseKeys() { return s_houseKeys; }
bool keyFree(int key) {
  std::lock_guard<std::mutex> lk(mtx);
  for (int s = 0; s < LIGHTS; s++) if (s_dev[s].type && s_key[s] == key) return false;
  return true;
}
void setHouseKeys(uint32_t keys) {
  keys &= HOUSE_KEYS_ALL;
  if (keys == s_houseKeys) return;
  s_houseKeys = keys; prefs.putUInt("hkeys", keys);
  presets::lookChanged();
}
void swapKeys(int a, int b) {
  if (a < 2 || b < 2 || a > DECK_KEYS || b > DECK_KEYS || a == b) return;
  {
    std::lock_guard<std::mutex> lk(mtx);
    for (uint8_t &k : s_key) k = k == a ? b : k == b ? a : k;
    prefs.putBytes("dkeys", s_key, sizeof(s_key));
  }
  if (isHouseKey(a) != isHouseKey(b)) setHouseKeys(s_houseKeys ^ (1u << (a - 1) | 1u << (b - 1)));
}
String setKeyLights(int key, const String &slots) {
  if (key < 2 || key > DECK_KEYS) return "That key can't be changed.";
  uint32_t in = 0;
  for (int from = 0; from < (int)slots.length();) {
    int c = slots.indexOf(',', from); if (c < 0) c = slots.length();
    const int s = slots.substring(from, c).toInt(); from = c + 1;
    if (s < 0 || s >= LIGHTS || !s_dev[s].type) return "That light isn't in Settings any more.";
    in |= 1u << s;
  }
  {
    std::lock_guard<std::mutex> lk(mtx);
    for (int s = 0; s < LIGHTS; s++) {
      if (in >> s & 1) s_key[s] = key;
      else if (s_key[s] == key) s_key[s] = 0;
    }
    prefs.putBytes("dkeys", s_key, sizeof(s_key));
  }
  setHouseKeys(s_houseKeys | 1u << (key - 1));
  presets::lookChanged();
  logf("deck key %d: %d house light%s", key, __builtin_popcount(in), __builtin_popcount(in) == 1 ? "" : "s");
  return "";
}

// Slots on deck key i (0-23), in page order; returns how many.
static int deckSlots(int i, int out[LIGHTS]) {
  int o[LIGHTS]; const int n = ordered(o);
  int c = 0;
  for (int k = 0; k < n; k++) if (s_key[o[k]] == i + 1) out[c++] = o[k];
  return c;
}

DeckKey deckKey(int i) {
  DeckKey k{};
  std::lock_guard<std::mutex> lk(mtx);
  if (!s_on) return k;
  int sl[LIGHTS]; const int n = deckSlots(i, sl);
  if (!n) return k;
  strlcpy(k.name, s_dev[sl[0]].name, sizeof(k.name));
  if (n > 1) {                                      // the words their names start with alike, else "Track +1"
    size_t len = strlen(k.name);
    for (int j = 1; j < n; j++) {
      size_t c = 0; const char *b = s_dev[sl[j]].name;
      while (c < len && k.name[c] == b[c]) c++;
      if (c < len || (b[c] && b[c] != ' ')) while (c && !(k.name[c] == ' ' && (!b[c] || b[c] == ' '))) c--;   // whole words only
      len = c;
    }
    while (len && k.name[len - 1] == ' ') len--;
    if (len) k.name[len] = 0; else snprintf(k.name, sizeof(k.name), "%s +%d", s_dev[sl[0]].name, n - 1);
  }
  for (int j = 0; j < n; j++) {
    const Live &l = s_live[sl[j]];
    const bool dim = s_dev[sl[j]].type == Dimmer;
    k.dimmers |= dim; k.online |= l.online; k.pinned |= s_pin[sl[j]];
    if (l.on) { k.on = true; if (dim) k.level = max<uint8_t>(k.level, max<uint8_t>(l.level, 1)); }
  }
  return k;
}

void deckTap(int i) {
  std::lock_guard<std::mutex> lk(mtx);
  if (!s_on) return;
  int sl[LIGHTS]; const int n = deckSlots(i, sl);
  if (!n) return;
  bool anyOn = false;
  for (int j = 0; j < n; j++) anyOn |= s_live[sl[j]].on;
  for (int j = 0; j < n; j++) {
    const int s = sl[j];
    if (s_dev[s].type != Dimmer) { want(s, !anyOn, !anyOn, 0); continue; }
    if (anyOn) { want(s, false, 0, 0); if (s_scaled[s]) s_base[s] = 0; continue; }
    // On at the current brightness, like a zone (not its last level); from now on Lights -/+ dims it, whether
    // or not the playing preset set it (the deck has no other way to).
    s_scaled[s] = true; s_base[s] = 255; s_was[s] = 0;
    want(s, true, constrain(lroundf(s_base[s] * s_master / 100.0f), KEY_ON_MIN, 255), 0);
  }
  presets::stageTouched();
  if (anyOn) presets::checkOff();
  logf("deck: %s turned %s", s_dev[sl[0]].name, anyOn ? "off" : "on");
}

// Its key held and Lights -/+ pressed: only this key's dimmers, up to full whatever the master is.
void deckTrim(int i, int dir, int step) {
  std::lock_guard<std::mutex> lk(mtx);
  if (!s_on) return;
  int sl[LIGHTS]; const int n = deckSlots(i, sl);
  for (int j = 0; j < n; j++) {
    const int s = sl[j];
    if (s_dev[s].type != Dimmer) continue;
    // Where it is, or is going: its own report is late while it's being changed.
    const bool sent = s_cmdKnown[s] && (s_fade[s].active || millis() - s_cmdAt[s] < SETTLE_MS);
    if (!s_live[s].online || !(sent ? s_cmdOn[s] : s_live[s].on)) continue;      // off: nothing to change
    const int now = max(1L, lroundf((sent ? s_cmdLevel[s] : s_live[s].level) / 2.55f));
    if (!s_scaled[s]) { s_scaled[s] = true; s_base[s] = s_master > 0 ? now * 255.0f / s_master : now * 2.55f; }
    float base;
    if (dir) {
      if (!s_was[s]) s_was[s] = s_base[s];
      const float v = constrain(now < step && dir > 0 ? step : now + dir * step, 1, 100) * 2.55f;
      base = s_master > 0 ? v * 100.0f / s_master : v;
    } else { if (!s_was[s]) continue; base = s_was[s]; s_was[s] = 0; }
    s_base[s] = base;
    const int out = constrain(lroundf(s_master > 0 ? base * s_master / 100.0f : base), 1, 255);
    want(s, true, out, 0);
    if (s_ctrl[s]) presets::markManual();
    logf("deck: %s alone to %ld %%", s_dev[s].name, lroundf(out / 2.55f));
  }
}

// The key held: pin its light(s), or let them go again.
void deckPin(int i) {
  std::lock_guard<std::mutex> lk(mtx);
  if (!s_on) return;
  int sl[LIGHTS]; const int n = deckSlots(i, sl);
  if (!n) return;
  bool any = false;
  for (int j = 0; j < n; j++) any |= s_pin[sl[j]];
  for (int j = 0; j < n; j++) { s_pin[sl[j]] = !any; if (!any) s_ctrl[sl[j]] = false; }
  presets::stageTouched();                     // it changes what a save takes in
  logf("deck: %s %s", s_dev[sl[0]].name, any ? "unpinned: presets set it again" : "pinned: presets leave it alone");
}

// A light that isn't pinned is on (or going on): Off's key isn't green then. Just after a
// command the light's own report is still the old one, so the command counts.
bool unpinnedOn() {
  std::lock_guard<std::mutex> lk(mtx);
  if (!s_on) return false;
  for (int s = 0; s < LIGHTS; s++) {
    if (!s_dev[s].type || s_pin[s] || !s_live[s].online) continue;
    if (s_cmdKnown[s] && millis() - s_cmdAt[s] < SETTLE_MS ? s_cmdOn[s] : s_live[s].on) return true;
  }
  return false;
}

bool anyOn() {
  std::lock_guard<std::mutex> lk(mtx);
  if (!s_on) return false;
  for (int s = 0; s < LIGHTS; s++) if (s_dev[s].type && s_live[s].online && s_live[s].on) return true;
  return false;
}

void nowOff() {
  std::lock_guard<std::mutex> lk(mtx);
  s_activeLook = 1;
  for (int s = 0; s < LIGHTS; s++) if (!s_pin[s]) { s_ctrl[s] = s_scaled[s] = false; s_base[s] = s_was[s] = 0; }
}

void allOff() {
  std::lock_guard<std::mutex> lk(mtx);
  if (!s_on) return;
  for (int s = 0; s < LIGHTS; s++) {
    if (!s_dev[s].type) continue;
    want(s, false, 0, 0);
    if (s_dev[s].type == Dimmer && s_scaled[s]) s_base[s] = 0;
  }
  presets::stageTouched();
  presets::checkOff();
  logf("deck: all house lights off");
}

// ---- settings ----
String configJson(bool withPassword) {
  String devs = devicesJson();
  std::lock_guard<std::mutex> lk(mtx);
  String j = "{\"on\":" + String(s_on ? "true" : "false") + ",\"user\":\"" + net::jsonEscape(s_user) + "\"";
  j += ",\"passSet\":" + String(s_pass.length() ? "true" : "false") + ",\"step\":" + String(s_stepMs);
  j += ",\"kasaSet\":" + String(s_kasaSet ? "true" : "false") + ",\"kuser\":\"" + net::jsonEscape(s_kasaUser) + "\"";
  if (withPassword && s_kasaSet) {                     // backups: the login's hash, so a restore keeps working
    j += ",\"kauth\":\"";
    for (uint8_t b : s_kasaAuth) { char x[3]; snprintf(x, sizeof(x), "%02x", b); j += x; }
    j += "\"";
  }
  if (withPassword) j += ",\"pass\":\"" + net::jsonEscape(s_pass) + "\"";
  return j + ",\"devices\":" + devs + "}";
}

static bool validNode(const String &n) {
  if (n.isEmpty() || n.length() > NODE_MAX) return false;
  for (char c : n) if (!(isalnum((unsigned char)c) || c == '-' || c == '_')) return false;
  return true;
}

String saveConfig(bool on, const String &user, const String &pass, const String &devs, int stepMs,
                  const String &kasaUser0, const String &kasaPass, const String &kasaHash) {
  String kasaUser = kasaUser0; kasaUser.trim();
  if (kasaHash.length() && kasaHash.length() != 64) return "Bad TP-Link login in the backup.";
  if (!kasaHash.length() && !kasaPass.length() && kasaUser.length() && kasaUser != s_kasaUser)
    return "Enter the TP-Link password for that email.";
  if (kasaPass.length() && !kasaUser.length()) return "Enter the TP-Link email too.";
  String u = user; u.trim();
  if (on && u.isEmpty()) return "Enter a username for the lights.";
  if (u.length() > 32 || pass.length() > 64) return "Username up to 32 and password up to 64 characters.";
  if (pass.length() && pass.length() < 8) return "Use a password of at least 8 characters.";
  if (stepMs && (stepMs < 100 || stepMs > 1000)) return "Dimmer updates: 100 to 1000 ms.";
  // Parse the list first; nothing changes unless all of it is good.
  Dev nd[LIGHTS]; memset(nd, 0, sizeof(nd));
  bool used[LIGHTS] = {false};
  struct Row { int slot; uint8_t type; uint8_t minLevel; uint8_t key; bool demo; String node, name; };
  Row rows[LIGHTS]; int count = 0;
  int from = 0;
  while (from < (int)devs.length()) {
    int nl = devs.indexOf('\n', from); if (nl < 0) nl = devs.length();
    String line = devs.substring(from, nl); from = nl + 1;
    line.trim(); if (line.isEmpty()) continue;
    if (count >= LIGHTS) return "Up to " + String(LIGHTS) + " lights.";
    const int a = line.indexOf('|'), b = line.indexOf('|', a + 1), c = line.indexOf('|', b + 1), d = line.indexOf('|', c + 1);
    if (a < 0 || b < 0 || c < 0 || d < 0) return "Bad light list.";
    Row &r = rows[count];
    r.slot = line.substring(0, a).toInt();
    const String t = line.substring(a + 1, b);
    r.type = t == "dimmer" ? Dimmer : t == "switch" ? Switch : t == "kasa" ? Kasa : None;
    r.node = line.substring(b + 1, c); r.node.trim();
    r.minLevel = (uint8_t)constrain(line.substring(c + 1, d).toInt(), 0, 128);
    const int kc = line.indexOf(',', c + 1);
    r.key = kc > 0 && kc < d ? (uint8_t)line.substring(kc + 1, d).toInt() : KEY_NEW;   // Settings sends none; -1 (older backups) = KEY_UNSET
    if ((r.key > DECK_KEYS && r.key != KEY_UNSET) || line[kc + 1] == ',') r.key = KEY_NEW;
    const int dc = kc > 0 && kc < d ? line.indexOf(',', kc + 1) : -1;
    r.demo = dc > 0 && dc < d && line[dc + 1] == '1';
    r.name = line.substring(d + 1); r.name.trim();
    if (!r.type) return "Pick dimmer or switch for each light.";
    if (r.name.isEmpty() || r.name.length() > LABEL_MAX) return "Light names are 1-" + String(LABEL_MAX) + " characters.";
    if (r.demo && r.node.isEmpty()) {}                   // its address can come later
    else if (r.type == Kasa) {
      IPAddress ip;
      const String mac = kasa::normMac(r.node);
      if (mac.length()) r.node = mac;
      else if (!ip.fromString(r.node)) return "\"" + r.name + "\": enter the Kasa switch's IP or MAC address.";
    }
    else if (r.node.isEmpty()) return "\"" + r.name + "\": enter its ESPHome name.";
    else if (!validNode(r.node)) return "\"" + r.node + "\": ESPHome names use letters, numbers, - and _ (up to 31).";
    for (int k = 0; k < count; k++) if (r.node.length() && rows[k].node == r.node) return "\"" + r.node + "\" is in the list twice.";
    if (r.slot >= 0 && r.slot < LIGHTS && !used[r.slot]) used[r.slot] = true; else r.slot = -1;
    count++;
  }
  bool anyEsp = false;
  for (int i = 0; i < count; i++) anyEsp |= !rows[i].demo && (rows[i].type == Dimmer || rows[i].type == Switch);
  if (on && anyEsp && pass.isEmpty() && s_pass.isEmpty()) return "ESPHome lights need an MQTT password: set one under ESPHome devices first.";
  bool fresh[LIGHTS] = {false};
  for (int i = 0; i < count; i++) {                // new lights take free slots
    if (rows[i].slot >= 0) continue;
    for (int s = 0; s < LIGHTS; s++) if (!used[s]) { used[s] = fresh[s] = true; rows[i].slot = s; break; }
  }
  std::lock_guard<std::mutex> lk(mtx);
  for (int i = 0; i < count; i++) {
    Dev &d = nd[rows[i].slot];
    strlcpy(d.name, rows[i].name.c_str(), sizeof(d.name));
    strlcpy(d.node, rows[i].node.c_str(), sizeof(d.node));
    d.type = rows[i].type; d.order = i; d.minLevel = d.type == Dimmer ? rows[i].minLevel : 0;
  }
  // A new address is the same light: its presets stay. A light that's gone,
  // a new one in its place, or a change of type starts fresh in every preset: Off in Off, Leave in the others.
  bool looksChanged = false;
  for (int s = 0; s < LIGHTS; s++) {
    if (nd[s].type == s_dev[s].type && !strcmp(nd[s].node, s_dev[s].node)) continue;
    s_live[s] = Live(); s_real[s] = Live(); s_want[s] = Want(); s_fade[s] = Fade(); s_scaled[s] = false; s_ctrl[s] = false; s_pin[s] = false; s_kip[s] = "";
    if (nd[s].type && nd[s].type == s_dev[s].type && !fresh[s]) continue;
    for (Look &l : s_look) {
      const uint8_t m = &l == &s_look[0] && nd[s].type ? Off : Leave;
      if (l.mode[s] != m) { l.mode[s] = m; l.level[s] = 0; looksChanged = true; }
    }
  }
  memcpy(s_dev, nd, sizeof(s_dev));
  uint32_t dm = 0;
  for (int i = 0; i < count; i++) if (rows[i].demo) dm |= 1u << rows[i].slot;
  for (int s = 0; s < LIGHTS; s++) {
    if ((s_demo ^ dm) >> s & 1) {                                     // switched: nothing queued crosses over
      s_want[s] = Want(); s_fade[s] = Fade(); s_cmdKnown[s] = false;
      if (dm >> s & 1) s_real[s] = s_live[s]; else s_live[s] = s_real[s];
    }
    if (dm >> s & 1) s_live[s].online = true;
  }
  if (dm != s_demo) { s_demo = dm; prefs.putUInt("demo", dm); }
  // An ESPHome light that connected before it was in the list (or before its address was): it's here.
  if (s_broker) s_broker->relist();
  for (int i = 0; i < count; i++)                                    // no key sent: a light that was there keeps its own
    if (rows[i].key != KEY_NEW || fresh[rows[i].slot] || s_key[rows[i].slot] > DECK_KEYS) s_key[rows[i].slot] = rows[i].key;
  for (int s = 0; s < LIGHTS; s++) if (!nd[s].type) s_key[s] = KEY_NEW;
  fillKeys();
  prefs.putBytes("dkeys", s_key, sizeof(s_key));
  prefs.putBytes("devs", s_dev, sizeof(s_dev));
  if (looksChanged) for (int n = 1; n <= presets::COUNT; n++) storeLook(n);
  s_user = u; prefs.putString("user", u);
  if (stepMs) { s_stepMs = stepMs; prefs.putUShort("step", stepMs); }
  if (kasaHash.length() == 64) {                                    // restore from a backup
    for (int i = 0; i < 32; i++) s_kasaAuth[i] = (uint8_t)strtol(kasaHash.substring(2 * i, 2 * i + 2).c_str(), nullptr, 16);
    s_kasaSet = true; prefs.putBytes("kauth", s_kasaAuth, 32);
    s_kasaUser = kasaUser; prefs.putString("kuser", kasaUser);
  } else if (kasaPass.length()) {                                     // new or changed login
    klap::authHash(std::string(kasaUser.c_str()), std::string(kasaPass.c_str()), s_kasaAuth);
    s_kasaSet = true; prefs.putBytes("kauth", s_kasaAuth, 32);
    s_kasaUser = kasaUser; prefs.putString("kuser", kasaUser);
  } else if (!kasaUser.length() && s_kasaSet) {                       // email cleared: forget the login
    s_kasaSet = false; memset(s_kasaAuth, 0, 32); prefs.remove("kauth");
    s_kasaUser = ""; prefs.remove("kuser");
  }
  if (pass.length()) { s_pass = pass; prefs.putString("pass", pass); }
  const bool wasOn = s_on;
  s_on = on; prefs.putBool("on", on);
  logf("settings saved: %d light%s, broker %s", count, count == 1 ? "" : "s", on ? "on" : "off");
  // Turning it off takes effect at the next restart (the broker stays up until then
  // but sends nothing).
  return "";
}

// ---- presets ----
// What preset n does with the house lights. A zone leaves them alone, whatever was stored for it.
const Look &look(int n) {
  static const Look none = {};
  return presets::isZone(n) ? none : s_look[constrain(n, 1, presets::COUNT) - 1];
}

String lookJson(int n) {
  std::lock_guard<std::mutex> lk(mtx);
  const Look &l = look(n);
  String j = "[";
  for (int s = 0; s < LIGHTS; s++) {
    if (s) j += ',';
    j += "[" + String(l.mode[s]) + "," + String(l.level[s]) + "]";
  }
  return j + "]";
}

String saveLook(int n, const String &csv) {
  if (n < 1 || n > presets::COUNT) return "No such preset.";
  Look nl; memset(&nl, 0, sizeof(nl));
  int from = 0;
  for (int s = 0; s < LIGHTS && from < (int)csv.length(); s++) {
    int c = csv.indexOf(',', from); if (c < 0) c = csv.length();
    const String item = csv.substring(from, c); from = c + 1;
    const int colon = item.indexOf(':');
    const int m = item.substring(0, colon < 0 ? item.length() : colon).toInt();
    const int lv = colon < 0 ? 0 : item.substring(colon + 1).toInt();
    nl.mode[s] = m == Off ? Off : m == On ? On : Leave;
    nl.level[s] = (uint16_t)constrain(lv, 0, LOOK_MAX);
  }
  std::lock_guard<std::mutex> lk(mtx);
  for (int s = 0; s < LIGHTS; s++) {
    if (!s_dev[s].type || presets::isZone(n)) { nl.mode[s] = Leave; nl.level[s] = 0; }
    if (onOff(s_dev[s].type) || nl.mode[s] != On) nl.level[s] = 0;
    else if (!nl.level[s]) nl.level[s] = 255;
  }
  if (!memcmp(&nl, &s_look[n - 1], sizeof(Look))) return "";
  s_look[n - 1] = nl;
  storeLook(n);
  return "";
}

static Look merged(uint32_t mask) {
  Look m = {};
  for (int n = 1; n <= presets::COUNT; n++) {
    if (!(mask & (1u << n))) continue;
    const Look &l = look(n);
    for (int s = 0; s < LIGHTS; s++) {
      if (l.mode[s] == On) { if (m.mode[s] != On) m.level[s] = 0; m.mode[s] = On; m.level[s] = max(m.level[s], l.level[s]); }
      else if (l.mode[s] == Off && m.mode[s] == Leave) m.mode[s] = Off;
    }
  }
  return m;
}
static void scaleNow(int s, uint16_t fadeDs = 0) {
  if (s_scaled[s] && s_dev[s].type == Dimmer) want(s, true, (int)min(255L, lroundf(s_base[s] * s_master / 100.0f)), min<uint16_t>(fadeDs, 600));
}
// The brightness goes back to 100 % with a recall (not with a grand master): a light the recall
// doesn't set stays at its level, and still follows Lights -/+.
static void keepLevel(int s, int was) {
  if (s_scaled[s] && !presets::grandMaster()) s_base[s] *= was / 100.0f;
}
static void applyLocked(const Look &l, uint16_t fadeDs) {
  const int was = s_master;
  s_master = 100;
  for (int s = 0; s < LIGHTS; s++) {
    s_ctrl[s] = s_dev[s].type && !s_pin[s] && l.mode[s] != Leave;
    if (!s_ctrl[s]) { keepLevel(s, was); continue; }
    s_scaled[s] = false; s_was[s] = 0;
    const bool dim = s_dev[s].type == Dimmer, on = l.mode[s] == On;
    want(s, on, dim ? (on ? l.level[s] : 0) : on, min<uint16_t>(fadeDs, 600));
    if (dim && on) { s_scaled[s] = true; s_base[s] = l.level[s]; }
  }
}

void recall(int n, uint16_t fadeDs) {
  if (!s_begun || n < 1 || n > presets::COUNT) return;
  std::lock_guard<std::mutex> lk(mtx);
  s_activeLook = n;
  applyLocked(look(n), fadeDs);
}

void keepAll() {
  if (!s_begun || presets::grandMaster()) return;
  std::lock_guard<std::mutex> lk(mtx);
  for (int s = 0; s < LIGHTS; s++) keepLevel(s, s_master);
  s_master = 100;
}

void recallMask(uint32_t mask, uint16_t fadeDs) {
  if (!s_begun) return;
  std::lock_guard<std::mutex> lk(mtx);
  s_activeLook = 0;
  applyLocked(merged(mask), fadeDs);
}

void mergeInto(int n, uint32_t mask, bool fresh) {
  if (n < 2 || n > presets::COUNT || presets::isZone(n)) return;
  std::lock_guard<std::mutex> lk(mtx);
  // Only the lights the playing preset(s) set; the rest keep preset n's own setting.
  const Look m = merged(mask);
  Look l = s_look[n - 1];
  for (int s = 0; s < LIGHTS; s++) if (m.mode[s] != Leave && !s_pin[s] && (fresh || l.mode[s] != Leave)) { l.mode[s] = m.mode[s]; l.level[s] = m.level[s]; }
  if (!memcmp(&l, &s_look[n - 1], sizeof(Look))) return;
  s_look[n - 1] = l;
  storeLook(n);
}

// The grand master after a recall: only the lights the recall set (the others have it already).
void masterAfterRecall(int pct, uint16_t fadeDs) {
  if (!s_begun) return;
  std::lock_guard<std::mutex> lk(mtx);
  s_master = pct;
  for (int s = 0; s < LIGHTS; s++) if (s_ctrl[s]) scaleNow(s, fadeDs);
}

void master(int pct) {
  if (!s_begun) return;
  std::lock_guard<std::mutex> lk(mtx);
  s_master = pct;
  for (int s = 0; s < LIGHTS; s++) scaleNow(s);
}

void activate(int n) {
  if (!s_begun || n < 1 || n > presets::COUNT) return;
  std::lock_guard<std::mutex> lk(mtx);
  const Look &l = look(n);
  s_activeLook = n; s_master = 100;
  for (int s = 0; s < LIGHTS; s++) {
    if (s_pin[s]) { s_ctrl[s] = false; continue; }
    s_scaled[s] = s_dev[s].type == Dimmer && l.mode[s] == On;
    s_ctrl[s] = s_dev[s].type && l.mode[s] != Leave;
    if (s_scaled[s]) s_base[s] = l.level[s];
  }
}

// Saving what's playing into preset n: which house lights go in, as they are now (also if
// switched by hand): the ones it already sets. A blank preset has no settings to keep, so there
// it's the ones the playing preset(s) set, and any light that's on. A zone never takes any in.
// Pinned lights stay as preset n has them. mtx held.
static bool onNow(int s) { return s_fade[s].active ? s_fade[s].to > 0 : s_want[s].pending ? s_want[s].on : s_live[s].on; }
static bool goesIn(int s, int n, const Look &l, bool fresh) {
  return s_live[s].online && !s_pin[s] && !presets::isZone(n) && (l.mode[s] != Leave || (fresh && (s_ctrl[s] || onNow(s))));
}
// For a name: every light in page order; on = it's on and that goes into preset n, and no scene in
// scenes (bit m = preset m) has it on already.
std::vector<autoname::Item> nameLights(int n, bool fresh, uint32_t scenes) {
  std::vector<autoname::Item> v;
  std::lock_guard<std::mutex> lk(mtx);
  if (!s_on) return v;
  int o[LIGHTS]; const int cnt = ordered(o);
  for (int k = 0; k < cnt; k++) {
    const int s = o[k];
    bool on = onNow(s) && goesIn(s, n, look(n), fresh);
    for (int m = 2; m <= presets::COUNT && on; m++) if (scenes >> m & 1) on = look(m).mode[s] != On;
    v.push_back({s_dev[s].name, on});
  }
  return v;
}
bool asSaved(int n) {
  std::lock_guard<std::mutex> lk(mtx);
  if (!s_on) return true;
  for (int s = 0; s < LIGHTS; s++) if (s_dev[s].type && look(n).mode[s] == On && s_live[s].online && !onNow(s)) return false;
  return true;
}
// The same for a list as saveLook takes it.
std::vector<autoname::Item> nameLights(const String &csv) {
  bool on[LIGHTS] = {false};
  int from = 0;
  for (int s = 0; s < LIGHTS && from < (int)csv.length(); s++) {
    int c = csv.indexOf(',', from); if (c < 0) c = csv.length();
    on[s] = csv.substring(from, c).toInt() == On; from = c + 1;
  }
  std::vector<autoname::Item> v;
  std::lock_guard<std::mutex> lk(mtx);
  int o[LIGHTS]; const int cnt = ordered(o);
  for (int k = 0; k < cnt; k++) v.push_back({s_dev[o[k]].name, on[o[k]]});
  return v;
}

// From the web page ("Save faders to a preset"): the preset only, the stage stays as it is.
// A light as a preset stores it now.
static void lookNow(Look &l, int s, int pct) {
  const bool on = onNow(s);
  l.mode[s] = on ? On : Off;
  l.level[s] = on && s_dev[s].type == Dimmer
    ? (uint16_t)constrain(lroundf((s_scaled[s] ? s_base[s] : atFull(s_live[s].level)) * pct / 100.0f), 1L, (long)LOOK_MAX) : 0;
}
void captureInto(int n, int pct, bool fresh) {
  if (n < 2 || n > presets::COUNT) return;
  std::lock_guard<std::mutex> lk(mtx);
  Look l = s_look[n - 1];
  for (int s = 0; s < LIGHTS; s++) {
    if (s_dev[s].type && goesIn(s, n, l, fresh)) lookNow(l, s, pct);
  }
  if (!memcmp(&l, &s_look[n - 1], sizeof(Look))) return;
  s_look[n - 1] = l;
  storeLook(n);
}

void bake(int n, int pct, bool fresh) {
  if (n < 2 || n > presets::COUNT) return;
  std::lock_guard<std::mutex> lk(mtx);
  Look &l = s_look[n - 1];
  bool changed = false;
  if (presets::isZone(n)) { const Look none = {}; changed = memcmp(&l, &none, sizeof(l)); l = none; }   // left from before
  for (float &w : s_was) w = 0;                  // as it is now is what's saved
  for (int s = 0; s < LIGHTS; s++) {
    if (!s_dev[s].type) continue;
    const bool dim = s_dev[s].type == Dimmer;
    const bool on = onNow(s);
    s_ctrl[s] = !s_pin[s] && l.mode[s] != Leave;   // n is what's playing after the save
    if (goesIn(s, n, l, fresh)) {
      s_ctrl[s] = true;
      const uint8_t m = on ? On : Off;
      if (l.mode[s] != m) { l.mode[s] = m; changed = true; }
      if (!dim) continue;
      if (!on) { s_scaled[s] = false; continue; }
      if (!s_scaled[s]) {                        // turned on by hand: from now on it follows the master
        s_scaled[s] = true;
        s_base[s] = s_master > 0 ? s_live[s].level * 100.0f / s_master : s_live[s].level;
      }
    } else if (!s_scaled[s]) continue;
    // pct: the master baked into the preset (100 with a grand master, which stays).
    const uint16_t v = (uint16_t)constrain(lroundf(s_base[s] * pct / 100.0f), 1L, (long)LOOK_MAX);
    if (pct != 100) s_base[s] = v;
    if (!s_pin[s] && l.mode[s] == On && l.level[s] != v) { l.level[s] = v; changed = true; }
  }
  if (pct != 100) s_master = 100;
  if (changed) storeLook(n);
}

// Settings > DMX "scale presets": the preset's dimmer levels times f (capped at full).
void scaleLook(int n, float f) {
  if (n < 2 || n > presets::COUNT) return;
  std::lock_guard<std::mutex> lk(mtx);
  Look &l = s_look[n - 1];
  bool changed = false;
  for (int s = 0; s < LIGHTS; s++) {
    if (s_dev[s].type != Dimmer || l.mode[s] != On) continue;
    const uint16_t v = (uint16_t)constrain(lroundf(l.level[s] * f), 1L, (long)LOOK_MAX);
    if (v != l.level[s]) { l.level[s] = v; changed = true; }
  }
  if (changed) storeLook(n);
}

void forget(int n) {
  std::lock_guard<std::mutex> lk(mtx);
  memset(&s_look[n - 1], 0, sizeof(Look));
  char key[4]; snprintf(key, sizeof(key), "p%d", n);
  if (prefs.isKey(key)) prefs.remove(key);
  if (s_undoN == n) s_undoN = 0;
}

bool allLeave(int n) {
  std::lock_guard<std::mutex> lk(mtx);
  for (int s = 0; s < LIGHTS; s++) if (s_dev[s].type && look(n).mode[s] != Leave) return false;
  return true;
}

void deckLook(int n, int i, int pct) {
  if (n < 1 || n > presets::COUNT) return;
  std::lock_guard<std::mutex> lk(mtx);
  if (!s_on) return;
  int sl[LIGHTS]; const int cnt = deckSlots(i, sl);
  Look l = s_look[n - 1];
  bool any = false;
  for (int j = 0; j < cnt; j++) any |= l.mode[sl[j]] != Leave;
  for (int j = 0; j < cnt; j++) {
    const int s = sl[j];
    if (any) { l.mode[s] = Leave; l.level[s] = 0; }
    else if (n == 1) { l.mode[s] = Off; l.level[s] = 0; }       // Off turns lights off, whatever they are now
    else if (s_live[s].online) lookNow(l, s, pct);             // not connected: how it is isn't known
  }
  if (!memcmp(&l, &s_look[n - 1], sizeof(Look))) return;
  s_look[n - 1] = l;
  storeLook(n);
  if (presets::playing(n))                                     // which lights what's playing sets
    for (int j = 0; j < cnt; j++) {
      const int s = sl[j];
      bool set = false;
      for (int m = 1; m <= presets::COUNT; m++) set |= presets::playing(m) && look(m).mode[s] != Leave;
      s_ctrl[s] = set && !s_pin[s];
    }
  logf("deck: preset %d %s %s", n, any ? "leaves alone" : "now sets", s_dev[sl[0]].name);
}

LookKey lookKey(int n, int i) {
  LookKey k{};
  const DeckKey d = deckKey(i);
  if (!d.name[0]) return k;
  strlcpy(k.name, d.name, sizeof(k.name));
  std::lock_guard<std::mutex> lk(mtx);
  int sl[LIGHTS]; const int cnt = deckSlots(i, sl);
  const Look &l = look(n);
  for (int j = 0; j < cnt; j++) {
    const uint8_t m = l.mode[sl[j]];
    if (m == On || (m == Off && k.mode == Leave)) k.mode = m;
    if (m == On && s_dev[sl[j]].type == Dimmer) k.level = max(k.level, l.level[sl[j]]);
  }
  return k;
}

void keepForUndo(int n) {
  std::lock_guard<std::mutex> lk(mtx);
  if (!(s_undoN == n && millis() - s_undoAt < 30000)) { s_undoLook = s_look[n - 1]; s_undoN = n; }
  s_undoAt = millis();
}

void undo(int n) {
  std::lock_guard<std::mutex> lk(mtx);
  if (s_undoN != n) return;
  s_look[n - 1] = s_undoLook; s_undoN = 0;
  storeLook(n);
}

}  // namespace house
