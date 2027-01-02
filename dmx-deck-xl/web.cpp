// ESP32-DMX-Deck-XL — the Deck's own pages and APIs, on the shared web UI
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The shared parts (sign-in, Network, Update, backups, icons, accent colour, the
// captive portal) come from src/webui (esp-webui-core); this file adds the Lights,
// Settings, Users and Diagnostics pages, the live web socket and the hooks.
#include "web.h"
#include "web_styles.h"
#include "web_pages.h"
#include "app_config.h"
#include "board.h"
#include "settings.h"
#include "users.h"
#include "dmx.h"
#include "presets.h"
#include "deck.h"
#include "house.h"
#include "wifichip.h"
#include "icons.h"
#include "memwatch.h"
// Gzipped pages (scripts/build.sh makes pages_gz.h from this build's pages).
#if __has_include("pages_gz.h")
#include "pages_gz.h"
#define SEND_PAGE(r, NAME)       webui::sendGzip(r, "text/html", NAME, NAME##_GZ, false)
#define SEND_FILE(r, type, NAME) webui::sendGzip(r, type, NAME, NAME##_GZ, true)
#else
#define SEND_PAGE(r, NAME)       webui::sendPage(r, NAME)
#define SEND_FILE(r, type, NAME) webui::sendProgmem(r, type, NAME, true)
#endif
#include "src/webui/webui.h"
#include "src/webui/net.h"
#include <memory>
#include <mutex>
#include <vector>

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

using webui::sendJson;
using webui::sendProgmem;
using webui::formArg;
using webui::intArg;

namespace web {

static AsyncWebServer &server = webui::server();

// ---- Diagnostics page and the live state pushed to the Lights page ----------

static String dmxJson() {
  String j = "{\"on\":" + String(dmx::output() ? "true" : "false");
  j += ",\"forced\":" + String(dmx::forcedOff() ? "true" : "false");
  j += ",\"mode\":\"" + String(dmx::modeName()) + "\",\"held\":" + String(presets::held() ? "true" : "false");
  j += ",\"locked\":" + String(deck::locked() ? "true" : "false");
  j += ",\"hb\":" + String(dmx::handbacks());
  j += ",\"slots\":" + String(dmx::frameSlots());
  j += ",\"fps\":" + String(dmx::framesPerSecond(), 1);
  // DMX input (listen): the console signal
  const uint32_t age = dmx::inputAgeMs();
  j += ",\"in\":{\"fps\":" + String(dmx::inputFps(), 1) + ",\"slots\":" + String(dmx::inputSlots());
  j += ",\"age\":" + String(age == UINT32_MAX ? -1 : (long)min(age, (uint32_t)3600000));
  j += ",\"bad\":" + String(dmx::inputBadFrames()) + ",\"err\":" + String(dmx::inputErrors()) + "}";
  // Presets page: active preset, preset-list version, and the preset channels on stage
  j += ",\"active\":" + String(presets::active()) + ",\"sv\":" + String(presets::version());
  j += ",\"master\":" + String(presets::master()) + ",\"fmode\":\"" + presets::fadeModeName() + "\"";
  j += ",\"fading\":" + String(presets::fading() ? "true" : "false");
  j += ",\"stage\":[";
  // In Console mode "on stage" is what the console is sending.
  const bool con = dmx::mode() == dmx::Mode::Console;
  for (int i = 0; i < presets::channels(); i++) {
    if (i) j += ',';
    j += String(con ? dmx::inputLevel(presets::firstChannel() + i) : dmx::get(presets::firstChannel() + i));
  }
  j += "],\"raw\":" + presets::rawJson() + ",\"manual\":" + String(presets::manual() ? "true" : "false");
  j += ",\"deck\":" + deck::json() + ",\"faces\":" + deck::facesJson() + ",\"page\":" + String(deck::page());
  j += ",\"hs\":" + (house::enabled() ? house::stateJson() : String("[]"));   // off: hidden on the Lights page
  return j + "}";
}

// Live updates for the Lights and Diagnostics pages: the device pushes its state
// when it changes (at most every 100 ms, and at least every second for the frame
// rate); the page sends slider moves as "<channel>=<level>".
static AsyncWebSocket ws("/ws");
static uint32_t s_wsLastPush = 0;
static String   s_wsLast;

// Open pages, so a sign-out can close them. Lock order (CLAUDE.md in src/webui):
// never call the web socket while holding s_clMtx.
struct Client { uint32_t id; bool admin; };
static Client s_cl[16];
static std::mutex s_clMtx;
static volatile bool s_dropAll = false, s_dropOperators = false;

static void wsEvent(AsyncWebSocket *, AsyncWebSocketClient *c, AwsEventType type, void *arg, uint8_t *data, size_t len) {
  if (type == WS_EVT_CONNECT) {
    // Remember who this is (the lock applies to operators, not admins), and keep
    // the id so a sign-out can close the page (wsLoop).
    const auth::Role role = auth::roleOf((AsyncWebServerRequest *)arg);
    c->_tempObject = (void *)(intptr_t)role;
    // A page that stops reading (a phone asleep with the page open) would collect
    // queued updates until memory ran out: close it once its queue is full instead
    // (the page reconnects when it wakes). Queue length: WS_MAX_QUEUED_MESSAGES in build.sh.
    c->setCloseClientOnQueueFull(true);
    { std::lock_guard<std::mutex> lk(s_clMtx);
      for (auto &k : s_cl) if (!k.id) { k.id = c->id(); k.admin = role == auth::Role::Admin; break; } }
    c->text(dmxJson());
  } else if (type == WS_EVT_DISCONNECT) {
    std::lock_guard<std::mutex> lk(s_clMtx);
    for (auto &k : s_cl) if (k.id == c->id()) k.id = 0;
  } else if (type == WS_EVT_DATA) {
    memwatch::mark(memwatch::WsCmd, len);
    AwsFrameInfo *fi = (AwsFrameInfo *)arg;
    if (!fi->final || fi->index != 0 || fi->len != len || fi->opcode != WS_TEXT || len > 16) return;
    char buf[17]; memcpy(buf, data, len); buf[len] = 0;
    char *eq = strchr(buf, '=');
    if (!eq) return;
    *eq = 0;
    const bool admin = (auth::Role)(intptr_t)c->_tempObject == auth::Role::Admin;
    if (!strcmp(buf, "l")) { if (admin) deck::setLocked(atoi(eq + 1), "on the web page"); return; }   // "l=1/0"
    if (deck::locked() && !admin && (!strcmp(buf, "r") || !strcmp(buf, "c") || !strcmp(buf, "m") || !strcmp(buf, "f"))) return;
    if (buf[0] == 'h' && isdigit((unsigned char)buf[1])) {          // "h<slot>=<value>": a house light
      if (deck::locked() && !admin) return;
      house::set(atoi(buf + 1), atoi(eq + 1));
      return;
    }
    if (!strcmp(buf, "p")) { deck::togglePage(); return; }       // "p=1": the other deck page (as the deck's key)
    if (!strcmp(buf, "k") || !strcmp(buf, "x")) {                 // "k=<i>": light i on/off; "x=<i>": house key i
      if (deck::locked() && !admin) return;
      if (buf[0] == 'k') deck::channelTap(atoi(eq + 1)); else deck::houseTap(atoi(eq + 1));
      return;
    }
    if (!strcmp(buf, "y")) {                                       // "y=<i>": house key i held: pin / unpin
      if (!deck::locked() || admin) deck::housePin(atoi(eq + 1));
      return;
    }
    // The deck's command keys: "zo=1" zones off, "ho=1" house lights off, "rv=1" revert,
    // "un=1" undo the last save (with the sender's rights).
    if (!strcmp(buf, "zo") || !strcmp(buf, "ho") || !strcmp(buf, "rv") || !strcmp(buf, "un")) {
      if (deck::locked() && !admin) return;
      if (buf[0] == 'z') presets::zonesOff();
      else if (buf[0] == 'h') house::allOff();
      else if (buf[0] == 'r') presets::revert();
      else presets::undo((auth::Role)(intptr_t)c->_tempObject, "on the web (deck key)");
      return;
    }
    if (!strcmp(buf, "r")) presets::recall(atoi(eq + 1));          // "r=<preset>": recall
    else if (!strcmp(buf, "c")) presets::toggle(atoi(eq + 1));     // "c=<preset>": add to / take out of what's playing
    else if (!strcmp(buf, "m")) presets::masterStep(atoi(eq + 1)); // "m=1" / "m=-1": master step
    else if (!strcmp(buf, "f")) presets::cycleFadeMode();          // "f=1": Fast / Normal / Slow
    else if (!strcmp(buf, "b")) deck::brightnessStep(atoi(eq + 1)); // "b=1" / "b=-1": deck brightness
    else {                                                          // "<channel>=<level>"
      const int ch = atoi(buf), v = constrain(atoi(eq + 1), 0, 255);
      const int i = ch - presets::firstChannel();
      if (i >= 0 && i < presets::channels()) {                       // a preset channel: live fader
        if (deck::locked() && !admin) return;
        presets::liveSet(i, (uint8_t)v);
      } else dmx::set(ch, (uint8_t)v);
    }
  }
}

static void wsLoop() {
  static uint32_t lastCleanup = 0;
  const uint32_t now = millis();
  if (now - lastCleanup > 1000) { lastCleanup = now; ws.cleanupClients(4); }
  // Sign-outs: close the pages they cover, so those have to sign in again.
  if (s_dropAll || s_dropOperators) {
    const bool all = s_dropAll;
    s_dropAll = s_dropOperators = false;
    std::vector<uint32_t> ids;
    { std::lock_guard<std::mutex> lk(s_clMtx);
      for (auto &k : s_cl) if (k.id && (all || !k.admin)) ids.push_back(k.id); }
    for (uint32_t id : ids) ws.close(id);
  }
  if (!ws.count() || now - s_wsLastPush < 100) return;
  String j = dmxJson();
  if (j == s_wsLast && now - s_wsLastPush < 1000) return;
  s_wsLastPush = now; s_wsLast = j;
  memwatch::mark(memwatch::WsPush, j.length());
  const uint32_t lowBefore = webui::memLowest(), t0 = millis();
  ws.textAll(j);
  memwatch::after(memwatch::WsPush, lowBefore, t0);
}

void loop() { wsLoop(); }
int livePages() { return (int)ws.count(); }

static void addDmxRoutes() {
  ws.onEvent(wsEvent);
  // Double check at connect time (the access check also covers /ws).
  ws.handleHandshake([](AsyncWebServerRequest *r) { return auth::roleOf(r) >= auth::Role::User; });
  server.addHandler(&ws);
  server.on("/diagnostics", HTTP_GET, [](AsyncWebServerRequest *r) { SEND_PAGE(r, DMX_PAGE); });
  server.on("/api/dmx/output", HTTP_POST, [](AsyncWebServerRequest *r) {
    dmx::setOutput(formArg(r, "on") == "1"); sendJson(r, dmxJson());
  });
  // After the /api/dmx/... POST routes: a plain "/api/dmx" handler also matches "/api/dmx/...".
  server.on("/api/dmx", HTTP_GET, [](AsyncWebServerRequest *r) { sendJson(r, dmxJson()); });
}

// ---- Settings: deck, limits, recovery ----------------------------------------

static void addSettingsRoutes() {
  server.on("/api/settings/limits", HTTP_POST, [](AsyncWebServerRequest *r) {
    // Channels not sent (hidden ones) keep their maximum.
    uint8_t mx[presets::CHANNELS];
    for (int i = 0; i < presets::CHANNELS; i++)
      mx[i] = (uint8_t)constrain(intArg(r, ("m" + String(i)).c_str(), presets::maxPct(i)), 0, 255);
    const String err = presets::saveLimits(mx);
    if (err.length()) { r->send(400, "text/plain", err); return; }
    sendJson(r, presets::limitsJson());
  });
  static const auto deckSettings = [] {
    return "{\"maxBright\":" + String(deck::maxBrightness()) + ",\"corner\":" + String(deck::keyCorner()) + ",\"names\":" + (deck::suggestNames() ? "true" : "false") +
           ",\"cols\":" + deck::keyColoursJson(false) + ",\"defs\":" + deck::keyColoursJson(true) + "}";
  };
  server.on("/api/settings/deck", HTTP_GET, [](AsyncWebServerRequest *r) {
    sendJson(r, deckSettings());
  });
  server.on("/api/settings/deck", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (r->hasParam("maxBright", true)) deck::setMaxBrightness(intArg(r, "maxBright", 50));
    if (r->hasParam("corner", true)) deck::setKeyCorner(intArg(r, "corner", 10));
    if (r->hasParam("names", true)) deck::setSuggestNames(formArg(r, "names") == "1");
    for (int i = 0; i < deck::COLOURS; i++) {       // c0-c6 = "#rrggbb" (KeyColour); live: shown, not saved
      const String c = formArg(r, ("c" + String(i)).c_str());
      if (c.length() == 7 && c[0] == '#') deck::setKeyColour(i, strtoul(c.c_str() + 1, nullptr, 16), formArg(r, "live") != "1");
    }
    sendJson(r, deckSettings());
  });
  server.on("/api/settings/recovery", HTTP_GET, [](AsyncWebServerRequest *r) {
    sendJson(r, String("{\"deckReset\":") + (deck::resetAllowed() ? "true" : "false") + "}");
  });
  server.on("/api/settings/recovery", HTTP_POST, [](AsyncWebServerRequest *r) {
    deck::setResetAllowed(formArg(r, "deckReset") == "1");
    sendJson(r, String("{\"deckReset\":") + (deck::resetAllowed() ? "true" : "false") + "}");
  });
}

// ---- Lights page, presets, house lights, DMX settings --------------------------

// The presets JSON, streamed a piece at a time (presets::jsonPart): built whole it
// was about 20 KB, copied twice more on the way out, which a board without PSRAM
// couldn't always spare. full: also the deck's key faces and house lights, so the
// Lights page matches the deck.
static void sendPresets(AsyncWebServerRequest *r, bool full) {
  memwatch::mark(memwatch::Presets);
  struct State { auth::Role role; bool full; int part = 0; String cur; size_t off = 0; };
  auto st = std::make_shared<State>();
  st->role = auth::roleOf(r); st->full = full;
  AsyncWebServerResponse *res = r->beginChunkedResponse("application/json",
      [st](uint8_t *buf, size_t maxLen, size_t) -> size_t {
    size_t n = 0;
    while (n < maxLen) {
      if (st->off >= st->cur.length()) {                    // next piece
        st->off = 0;
        if (presets::jsonPart(st->role, st->part, st->cur)) { st->part++; continue; }
        if (st->part == presets::COUNT + 2) {               // after the list: the rest, then close
          st->part++;
          st->cur = !st->full ? String("}") :
              ",\"faces\":" + deck::facesJson() + ",\"page\":" + String(deck::page()) + ",\"locked\":" + (deck::locked() ? "true" : "false") +
              ",\"names\":" + (deck::suggestNames() ? "true" : "false") + ",\"hkeys\":" + String(house::houseKeys()) + ",\"kmap\":" + deck::keyMapJson() + ",\"hdev\":" + (house::enabled() ? house::devicesJson() : String("[]")) +
              ",\"hs\":" + (house::enabled() ? house::stateJson() : String("[]")) +
              ",\"hstep\":" + String(house::stepMs()) + "}";
          continue;
        }
        st->cur = String();
        break;                                              // done
      }
      const size_t k = min(maxLen - n, st->cur.length() - st->off);
      memcpy(buf + n, st->cur.c_str() + st->off, k);
      n += k; st->off += k;
    }
    return n;
  });
  res->addHeader("Cache-Control", "no-store");
  r->send(res);
}

static void addPresetRoutes() {
  server.on("/deck.css", HTTP_GET, [](AsyncWebServerRequest *r) { SEND_FILE(r, "text/css", DECK_CSS); });
  server.on("/faders.js", HTTP_GET, [](AsyncWebServerRequest *r) { SEND_FILE(r, "text/javascript", FADERS_JS); });
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *r) { SEND_PAGE(r, PRESETS_PAGE); });
  server.on("/lights", HTTP_GET, [](AsyncWebServerRequest *r) { webui::redirect(r, "/"); });
  server.on("/settings", HTTP_GET, [](AsyncWebServerRequest *r) { SEND_PAGE(r, SETTINGS_PAGE); });
  server.on("/api/presets", HTTP_GET, [](AsyncWebServerRequest *r) { sendPresets(r, true); });
  server.on("/api/presets/recall", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (deck::locked() && auth::roleOf(r) != auth::Role::Admin) { r->send(423, "text/plain", "The deck is locked."); return; }
    presets::recall(intArg(r, "n", 0));
    sendPresets(r, false);
  });
  server.on("/api/presets/save", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (deck::locked() && auth::roleOf(r) != auth::Role::Admin) { r->send(423, "text/plain", "The deck is locked."); return; }
    // Levels for the channels sent; the rest (hidden channels) keep what the preset has.
    uint16_t lv[presets::CHANNELS] = {0};
    { const int n = intArg(r, "n", 0); if (n >= 1 && n <= presets::COUNT) memcpy(lv, presets::get(n).level, sizeof(lv)); }
    String csv = formArg(r, "levels");
    for (int i = 0, from = 0; i < presets::CHANNELS && from <= (int)csv.length(); i++) {
      int c = csv.indexOf(',', from);
      lv[i] = (uint16_t)constrain(csv.substring(from, c < 0 ? csv.length() : c).toInt(), 0, (long)presets::LEVEL_MAX);
      if (c < 0) break;
      from = c + 1;
    }
    String fade = formArg(r, "fade"); fade.trim();
    uint16_t fadeDs = fade.isEmpty() ? presets::FADE_DEFAULT : (uint16_t)lroundf(fade.toFloat() * 10);
    String op = formArg(r, "op"), zone = formArg(r, "zone");
    const bool fresh = presets::blank(intArg(r, "n", 0));     // before it's saved
    String e;
    if (intArg(r, "n", 0) == 1) {               // Off: only its house lights can change (admin)
      if (auth::roleOf(r) != auth::Role::Admin) e = "Only the admin can change preset 1 (Off).";
      else if (!r->hasParam("house", true)) e = "Preset 1 (Off) can't be changed.";
    } else e = presets::save(intArg(r, "n", 0), formArg(r, "name"), lv, fadeDs,
                             op.isEmpty() ? -1 : (op == "1"), auth::roleOf(r), zone.isEmpty() ? -1 : (zone == "1"));
    if (e.isEmpty() && r->hasParam("house", true)) e = house::saveLook(intArg(r, "n", 0), formArg(r, "house"));
    // "Save faders to a preset": the house lights set by what's playing go in too
    // (as holding a preset key on the deck does).
    if (e.isEmpty() && r->hasParam("zones", true)) presets::setZonesOf(intArg(r, "n", 0), strtoul(formArg(r, "zones").c_str(), nullptr, 10));
    if (e.isEmpty() && formArg(r, "stage") == "1") {
      presets::setZonesOf(intArg(r, "n", 0), presets::playingZones());
      if (presets::combo() & ~2u) house::mergeInto(intArg(r, "n", 0), presets::combo() & ~2u, fresh);
      house::captureInto(intArg(r, "n", 0), presets::grandMaster() ? 100 : presets::master(), fresh);
    }
    // Put it on this deck key (2-24, admin).
    if (e.isEmpty() && intArg(r, "key", 0) && auth::roleOf(r) == auth::Role::Admin) e = deck::setKeyPreset(intArg(r, "key", 0), intArg(r, "n", 0));
    // Saved while previewed on stage: the stage now shows this preset.
    if (e.isEmpty() && formArg(r, "activate") == "1") presets::setActive(intArg(r, "n", 0));
    if (e.length()) r->send(400, "text/plain", e); else sendPresets(r, true);
  });
  // A name for these levels and house lights, "" = nothing to go by.
  server.on("/api/presets/suggest", HTTP_POST, [](AsyncWebServerRequest *r) {
    const int n = intArg(r, "n", 0);
    if (!presets::canEdit(n, auth::roleOf(r))) { r->send(403, "text/plain", "Only the admin can edit this preset."); return; }
    uint16_t lv[presets::CHANNELS] = {0};
    const String csv = formArg(r, "levels");
    for (int i = 0, from = 0; i < presets::CHANNELS && from < (int)csv.length(); i++) {
      int c = csv.indexOf(',', from); if (c < 0) c = csv.length();
      lv[i] = (uint16_t)constrain(csv.substring(from, c).toInt(), 0L, (long)presets::LEVEL_MAX); from = c + 1;
    }
    r->send(200, "text/plain", presets::suggest(n, lv, formArg(r, "house")));
  });
  server.on("/api/presets/delete", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (auth::roleOf(r) != auth::Role::Admin) { r->send(403, "text/plain", "Only the admin can delete presets."); return; }
    const int n = intArg(r, "n", 0);
    const String e = presets::remove(n);
    if (e.length()) { r->send(400, "text/plain", e); return; }
    deck::presetRemoved(n);
    sendPresets(r, true);
  });
  // Deck keys: "key" 2-24 with "lights" (slots) = for these house lights. Restore: "map" (preset
  // on each key) and "house" (the keys for house lights, as bits).
  server.on("/api/deck/keys", HTTP_POST, [](AsyncWebServerRequest *r) {
    String e;
    if (r->hasParam("map", true)) e = deck::setKeyMap(formArg(r, "map"));
    if (e.length()) {}
    else if (r->hasParam("house", true)) house::setHouseKeys(strtoul(formArg(r, "house").c_str(), nullptr, 10));
    else e = house::setKeyLights(intArg(r, "key", 0), formArg(r, "lights"));
    if (e.length()) r->send(400, "text/plain", e); else sendPresets(r, true);
  });
  server.on("/api/presets/undo", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (deck::locked() && auth::roleOf(r) != auth::Role::Admin) { r->send(423, "text/plain", "The deck is locked."); return; }
    const int n = presets::undoPreset();
    const String e = presets::undo(auth::roleOf(r), "on the web");
    if (e.isEmpty()) deck::saveUndone(n);
    if (e.length()) r->send(400, "text/plain", e); else sendPresets(r, false);
  });
  server.on("/api/house/config", HTTP_GET, [](AsyncWebServerRequest *r) {
    String j = house::configJson(false); j.remove(j.length() - 1);
    sendJson(r, j + ",\"hs\":" + house::stateJson() + "}");
  });
  server.on("/api/house/config", HTTP_POST, [](AsyncWebServerRequest *r) {
    const String e = house::saveConfig(formArg(r, "on") == "1", formArg(r, "user"), formArg(r, "pass"), formArg(r, "devs"),
                                      intArg(r, "step", 0), formArg(r, "kuser"), formArg(r, "kpass"),
                                      formArg(r, "khash"));
    if (e.length()) r->send(400, "text/plain", e); else sendJson(r, house::configJson(false));
  });
  server.on("/api/settings/dmx/scale", HTTP_POST, [](AsyncWebServerRequest *r) {
    const int n = presets::scaleToFull();
    r->send(200, "text/plain", n ? String(n) + (n == 1 ? " preset" : " presets") + " scaled." : String("Every preset already has a light at 100 %."));
  });
  server.on("/api/settings/dmx", HTTP_GET, [](AsyncWebServerRequest *r) { sendJson(r, presets::settingsJson()); });
  server.on("/api/settings/dmx", HTTP_POST, [](AsyncWebServerRequest *r) {
    // Names not sent (hidden channels) stay as they are; "count" missing = unchanged.
    String names[presets::CHANNELS];
    for (int i = 0; i < presets::CHANNELS; i++) {
      const String k = "n" + String(i);
      names[i] = r->hasParam(k, true) ? formArg(r, k.c_str()) : presets::channelName(i);
    }
    String fade = formArg(r, "fade");
    String e = presets::saveSettings(intArg(r, "first", 1), intArg(r, "count", presets::channels()), names,
                                     (uint16_t)lroundf(fade.toFloat() * 10));
    if (e.isEmpty() && formArg(r, "hback").length())
      e = presets::saveConsoleSettings(intArg(r, "hback", 0), intArg(r, "blinks", 2),
                                        formArg(r, "pwron").length() ? intArg(r, "pwron", 1) : -1);
    if (e.isEmpty() && formArg(r, "fast").length())
      e = presets::saveFadeSettings((uint16_t)lroundf(formArg(r, "fast").toFloat() * 10),
                                   (uint16_t)lroundf(formArg(r, "slow").toFloat() * 10), intArg(r, "mstep", 10),
                                   intArg(r, "mgrand", -1));
    if (e.length()) r->send(400, "text/plain", e); else sendJson(r, presets::settingsJson());
  });
}

// ---- Users page: the operator password ---------------------------------------------

static void addUserRoutes() {
  server.on("/api/wifichip/check", HTTP_POST, [](AsyncWebServerRequest *r) { webui::sendResult(r, wifichip::check()); });
  server.on("/api/wifichip/update", HTTP_POST, [](AsyncWebServerRequest *r) { webui::sendResult(r, wifichip::update()); });
  // Before the shared one (project routes come first): no scan while the chip is being updated.
  server.on("/api/scan", HTTP_GET, [](AsyncWebServerRequest *r) {
    sendJson(r, wifichip::updating() ? String("{\"error\":\"The Wi-Fi chip is being updated.\"}") : net::scanJson());
  });
  server.on("/api/wifichip", HTTP_GET, [](AsyncWebServerRequest *r) { sendJson(r, wifichip::json()); });
  server.on("/users", HTTP_GET, [](AsyncWebServerRequest *r) { SEND_PAGE(r, USERS_PAGE); });
  // pw: a new password ("" removes it); hash: from a backup.
  server.on("/api/users/operator", HTTP_POST, [](AsyncWebServerRequest *r) {
    webui::sendResult(r, r->hasParam("hash", true) ? users::importOperatorHash(formArg(r, "hash"))
                                                   : users::setOperatorPassword(formArg(r, "pw")));
  });
}

void begin() {
  addUserRoutes();
  addDmxRoutes();
  addPresetRoutes();
  addSettingsRoutes();
}

}  // namespace web

// ---- hooks for the shared web UI ---------------------------------------------------

namespace webui {

// Operators: the Lights page, its presets and live connection. Everything else: admin.
Need appNeed(const String &url) {
  if (url == "/" || url == "/lights" || url == "/ws" || url.startsWith("/api/presets") ||
      url == "/faders.js" || url == "/deck.css") return Need::User;
  return Need::Admin;
}

void appMe(String &j, const auth::Who &who) {
  if (who.role == auth::Role::Admin) j += ",\"operatorPassword\":" + String(users::operatorPasswordSet() ? "true" : "false");
  if (who.role == auth::Role::User) j += ",\"user\":{\"name\":\"Operator\"}";
}

// The Deck's part of the backup: the same layout as before the shared web UI.
void appBackup(String &j, bool secrets) {
  j += ",\"settings\":" + presets::settingsJson();
  j += ",\"deckMaxBright\":" + String(deck::maxBrightness()) + ",\"deckCorner\":" + String(deck::keyCorner()) + ",\"deckNames\":" + (deck::suggestNames() ? "true" : "false") + ",\"deckColours\":" + deck::keyColoursJson(false) +
       ",\"deckHouseKeys\":" + String(house::houseKeys()) + ",\"deckKeys\":" + deck::keyMapJson();
  j += ",\"presets\":[";
  for (int n = 1; n <= presets::COUNT; n++) {
    const presets::Preset &s = presets::get(n);
    if (n > 1) j += ',';
    j += "{\"n\":" + String(n) + ",\"name\":\"" + net::jsonEscape(s.name) + "\",\"levels\":[";
    for (int i = 0; i < presets::CHANNELS; i++) { if (i) j += ','; j += String(s.level[i]); }
    j += "],\"fade\":" + (s.fadeDs == presets::FADE_DEFAULT ? String("null") : String(s.fadeDs / 10.0, 1));
    j += ",\"op\":" + String(s.operatorEdit ? "true" : "false") + ",\"zone\":" + String(presets::isZone(n) ? "true" : "false") +
         ",\"zones\":" + String(presets::zonesOf(n)) + ",\"house\":" + house::lookJson(n) + "}";
  }
  j += "]";
  j += ",\"house\":" + house::configJson(secrets);   // the lights' MQTT password only with the secrets
  if (secrets) j += ",\"oper\":\"" + users::operatorHash() + "\"";
}

// A firmware update is being received: its flash writes stall the house task.
void appUpdating(bool on) { house::setUpdating(on); }

void appSignedOut(int user) {
  if (user < 0) web::s_dropAll = true; else web::s_dropOperators = true;
}

const AppIcons *appIcons() {
  static const AppIcons icons = {
    { TAB_32, TAB_32_LEN }, { TAB_48, TAB_48_LEN },
    { ICON_180, ICON_180_LEN }, { ICON_192, ICON_192_LEN }, { ICON_512, ICON_512_LEN },
  };
  return &icons;
}

}  // namespace webui
