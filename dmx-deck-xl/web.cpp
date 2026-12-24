// ESP32-DMX-Deck-XL — web server (Stage 1c)
// SPDX-License-Identifier: GPL-3.0-or-later
#include "web.h"
#include "net.h"
#include "web_styles.h"
#include "web_pages.h"
#include "ota.h"
#include "auth.h"
#include "app_config.h"
#include "settings.h"
#include "dmx.h"
#include "presets.h"
#include "deck.h"
#include "house.h"
#include "icons.h"
#include <Preferences.h>
#include <LittleFS.h>
#include <mutex>
#include <ESPAsyncWebServer.h>
#include <WiFi.h>

#ifndef CAPTIVE_DIAG
#define CAPTIVE_DIAG 0   // 1 = log every HTTP request while the hotspot is up
#endif

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

namespace web {

static AsyncWebServer server(80);
static String s_uploadError;
static bool   s_uploadDone = false;
static bool   s_started = false;
static volatile uint32_t s_factoryResetAt = 0;

bool started() { return s_started; }

static void wsLoop();

void loop() {
  wsLoop();
  if (s_factoryResetAt && (int32_t)(millis() - s_factoryResetAt) >= 0) settings::factoryReset();
}

// Changes with every new home-screen icon (see the icon section). Pages carry
// it on their icon links in place of ICONVER0, so a browser that kept an old
// icon (Firefox keeps them for good) fetches the new one.
static uint32_t s_iconVer = 1;

static void sendProgmem(AsyncWebServerRequest *req, const char *type, const char *data, bool cache) {
  if (!strcmp(type, "text/html") && strstr(data, "ICONVER0")) {
    // Same length in and out, so the page streams straight from flash.
    struct Patch { const char *data; size_t len; size_t at[4]; int n; char ver[9]; };
    auto p = std::make_shared<Patch>();
    p->data = data; p->len = strlen(data); p->n = 0;
    snprintf(p->ver, sizeof(p->ver), "%08lu", (unsigned long)(s_iconVer % 100000000UL));
    for (const char *f = strstr(data, "ICONVER0"); f && p->n < 4; f = strstr(f + 8, "ICONVER0")) p->at[p->n++] = f - data;
    AsyncWebServerResponse *r = req->beginResponse(type, p->len, [p](uint8_t *buf, size_t maxLen, size_t index) -> size_t {
      const size_t n = std::min(maxLen, p->len - index);
      memcpy(buf, p->data + index, n);
      for (int t = 0; t < p->n; t++)
        for (int k = 0; k < 8; k++) {
          const size_t pos = p->at[t] + k;
          if (pos >= index && pos < index + n) buf[pos - index] = p->ver[k];
        }
      return n;
    });
    r->addHeader("Cache-Control", cache ? "max-age=86400" : "no-store");
    req->send(r);
    return;
  }
  AsyncWebServerResponse *r = req->beginResponse(200, type, (const uint8_t *)data, strlen_P(data));
  r->addHeader("Cache-Control", cache ? "max-age=86400" : "no-store");
  req->send(r);
}

static String formArg(AsyncWebServerRequest *req, const char *name) {
  return req->hasParam(name, true) ? req->getParam(name, true)->value() : String();
}

static String statusJson() {
  String j = "{";
  j += "\"fw\":\"" FW_VERSION "\",";
  j += "\"mode\":\"" + String(net::modeName()) + "\",";
  j += "\"ssid\":\"" + net::jsonEscape(net::savedSsid()) + "\",";
  j += "\"hotspot\":\"" + net::hotspotSsid() + "\",";
  j += "\"host\":\"" + net::hostname() + "\",";
  j += "\"ip\":\"" + net::ip().toString() + "\",";
  j += "\"linked\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false") + ",";
  j += "\"rssi\":" + String(net::rssi()) + ",";
  if (WiFi.status() == WL_CONNECTED)
    j += "\"bssid\":\"" + WiFi.BSSIDstr() + "\",\"channel\":" + String(WiFi.channel()) + ",";
  j += "\"closesIn\":" + String(net::hotspotClosesIn()) + ",";
  j += "\"uptime\":" + String(millis() / 1000) + ",";
  j += "\"heap\":" + String(ESP.getFreeHeap());
  j += "}";
  return j;
}

// Captive-portal check URLs used by phones and laptops. In hotspot mode each
// gets an immediate redirect to the setup page (a non-"success" answer is
// what makes the OS show its "Sign in to network" prompt).
static const char *const PROBE_PATHS[] = {
  "/generate_204", "/gen_204",                          // Android / Chrome
  "/hotspot-detect.html", "/library/test/success.html", // Apple
  "/connecttest.txt", "/ncsi.txt", "/redirect",         // Windows
  "/canonical.html", "/success.txt",                    // Firefox, Ubuntu
};

static void redirectToPortal(AsyncWebServerRequest *r) {
  AsyncWebServerResponse *res = r->beginResponse(302, "text/html",
      "<html><body><a href='http://192.168.4.1/'>" APP_NAME " setup</a></body></html>");
  res->addHeader("Location", "http://" + net::ip().toString() + "/");
  res->addHeader("Cache-Control", "no-store");
  r->send(res);
}

// ---- access control ---------------------------------------------------------

enum class Need { Public, Operator, Admin };

static Need needFor(const String &url) {
  if (url == "/api/status") return Need::Operator;
  if (url == "/" || url == "/lights" || url.startsWith("/api/presets") || url == "/ws") return Need::Operator;
  if (url == "/network" || url == "/update" || url == "/users" || url == "/diagnostics" || url == "/settings")
    return Need::Admin;
  if (url == "/theme.css" || url == "/restore.js" || url == "/manifest.json" || url.startsWith("/icon-") || url.startsWith("/tab-") ||
      url == "/favicon.ico") return Need::Public;
  if (url.startsWith("/api/")) {
    if (url == "/api/me" || url == "/api/setup" || url == "/api/setup/restore" || url == "/api/logout" ||
        url.startsWith("/api/login")) return Need::Public;
    return Need::Admin;
  }
  return Need::Public;   // /login, /setup, /touch.css, captive-portal probes
}

static void redirect(AsyncWebServerRequest *r, const String &to) {
  AsyncWebServerResponse *res = r->beginResponse(302, "text/plain", "");
  res->addHeader("Location", to);
  res->addHeader("Cache-Control", "no-store");
  r->send(res);
}

static void sendJson(AsyncWebServerRequest *r, const String &j) {
  AsyncWebServerResponse *res = r->beginResponse(200, "application/json", j);
  res->addHeader("Cache-Control", "no-store");
  r->send(res);
}

// Checks every request; calls next() only if this browser may see it.
static void guard(AsyncWebServerRequest *r, ArMiddlewareNext next) {
  const String url = r->url();
  const Need need = needFor(url);
  if (need == Need::Public) { next(); return; }
  const bool api = url.startsWith("/api/");
  if (!auth::adminSet()) {                       // first run: set up the admin password
    if (api) r->send(401, "text/plain", "Set up the admin password first.");
    else redirect(r, "/setup");
    return;
  }
  const auth::Role role = auth::roleOf(r);
  const bool ok = need == Need::Operator ? role >= auth::Role::Operator
                :                          role == auth::Role::Admin;
  if (ok) { next(); return; }
  if (api) r->send(role == auth::Role::None ? 401 : 403, "text/plain",
                   role == auth::Role::None ? "Please sign in." : "Admin sign-in needed.");
  else redirect(r, "/login?next=" + url + (role == auth::Role::Operator ? "&admin=1" : ""));
}

static String meJson(AsyncWebServerRequest *r) {
  auth::Role role = auth::roleOf(r);
  String j = "{\"role\":\"" + String(auth::roleName(role)) + "\",";
  j += "\"adminSet\":" + String(auth::adminSet() ? "true" : "false");
  if (role == auth::Role::Admin) {
    j += ",\"operatorPassword\":" + String(auth::operatorPasswordSet() ? "true" : "false");
    j += ",\"sessions\":" + String(auth::sessionCount());
  }
  return j + "}";
}

// ---- Diagnostics page and the live state pushed to the Lights page ----------

static int intArg(AsyncWebServerRequest *r, const char *name, int def) {
  String v = formArg(r, name);
  return v.length() ? v.toInt() : def;
}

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

// Live updates for the DMX page: the device pushes its state when it
// changes (at most every 50 ms, and at least every second for the frame
// rate); the page sends slider moves as "<channel>=<level>".
static AsyncWebSocket ws("/ws");
static uint32_t s_wsLastPush = 0;
static String   s_wsLast;

static void wsEvent(AsyncWebSocket *, AsyncWebSocketClient *c, AwsEventType type, void *arg, uint8_t *data, size_t len) {
  if (type == WS_EVT_CONNECT) {
    // Remember who this is (the lock applies to operators, not admins).
    c->_tempObject = (void *)(intptr_t)auth::roleOf((AsyncWebServerRequest *)arg);
    c->text(dmxJson());
  } else if (type == WS_EVT_DATA) {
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
  if (!ws.count() || now - s_wsLastPush < 50) return;
  String j = dmxJson();
  if (j == s_wsLast && now - s_wsLastPush < 1000) return;
  s_wsLastPush = now; s_wsLast = j;
  ws.textAll(j);
}

static void addDmxRoutes() {
  ws.onEvent(wsEvent);
  // Double check at connect time (the access check also covers /ws).
  ws.handleHandshake([](AsyncWebServerRequest *r) { return auth::roleOf(r) >= auth::Role::Operator; });
  server.addHandler(&ws);
  // The test faders start at the presets' first channel; the DMX Test page
  // resets them to it each time it opens (a change there is just for that visit).
  server.on("/diagnostics", HTTP_GET, [](AsyncWebServerRequest *r) { sendProgmem(r, "text/html", DMX_PAGE, false); });
  server.on("/api/dmx/output", HTTP_POST, [](AsyncWebServerRequest *r) {
    dmx::setOutput(formArg(r, "on") == "1"); sendJson(r, dmxJson());
  });
  server.on("/api/dmx/imgtest", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (formArg(r, "colour") == "1") { deck::colourTest(); sendJson(r, dmxJson()); return; }
    if (formArg(r, "split") == "1") { deck::splitTest(); sendJson(r, dmxJson()); return; }
    if (formArg(r, "picture") == "1") { deck::pictureTest(); sendJson(r, dmxJson()); return; }
    deck::setImageTest(formArg(r, "small") == "1", intArg(r, "enc", 0));
    sendJson(r, dmxJson());
  });
  // After the /api/dmx/... POST routes: a plain "/api/dmx" handler also matches "/api/dmx/...".
  server.on("/api/dmx", HTTP_GET, [](AsyncWebServerRequest *r) { sendJson(r, dmxJson()); });
}

// ---- presets and DMX settings ------------------------------------------------

// ---- appearance: accent colour (Settings > Appearance) ----------------------

static Preferences uiPrefs;
static String s_accent;                   // "" = default

static bool validColour(const String &c) {
  if (c.length() != 7 || c[0] != '#') return false;
  for (int i = 1; i < 7; i++) if (!isxdigit((unsigned char)c[i])) return false;
  return true;
}

static void addAppearanceRoutes() {
  uiPrefs.begin("ui", false);
  s_accent = uiPrefs.getString("accent", "");
  // Tiny stylesheet after /touch.css; not cached, so a new colour shows on the next page load.
  server.on("/theme.css", HTTP_GET, [](AsyncWebServerRequest *r) {
    AsyncWebServerResponse *res = r->beginResponse(200, "text/css",
        s_accent.length() ? ":root{--accent:" + s_accent + "}" : String(""));
    res->addHeader("Cache-Control", "no-cache");
    r->send(res);
  });
  server.on("/api/settings/limits", HTTP_POST, [](AsyncWebServerRequest *r) {
    // Channels not sent (hidden ones) keep their maximum.
    uint8_t mx[presets::CHANNELS];
    for (int i = 0; i < presets::CHANNELS; i++)
      mx[i] = (uint8_t)constrain(intArg(r, ("m" + String(i)).c_str(), presets::maxPct(i)), 0, 255);
    const String err = presets::saveLimits(mx);
    if (err.length()) { r->send(400, "text/plain", err); return; }
    sendJson(r, presets::limitsJson());
  });
  server.on("/api/settings/deck", HTTP_GET, [](AsyncWebServerRequest *r) {
    sendJson(r, "{\"maxBright\":" + String(deck::maxBrightness()) + ",\"corner\":" + String(deck::keyCorner()) + "}");
  });
  server.on("/api/settings/deck", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (r->hasParam("maxBright", true)) deck::setMaxBrightness(intArg(r, "maxBright", 50));
    if (r->hasParam("corner", true)) deck::setKeyCorner(intArg(r, "corner", 10));
    sendJson(r, "{\"maxBright\":" + String(deck::maxBrightness()) + ",\"corner\":" + String(deck::keyCorner()) + "}");
  });
  server.on("/api/settings/recovery", HTTP_GET, [](AsyncWebServerRequest *r) {
    sendJson(r, String("{\"deckReset\":") + (deck::resetAllowed() ? "true" : "false") + "}");
  });
  server.on("/api/settings/recovery", HTTP_POST, [](AsyncWebServerRequest *r) {
    deck::setResetAllowed(formArg(r, "deckReset") == "1");
    sendJson(r, String("{\"deckReset\":") + (deck::resetAllowed() ? "true" : "false") + "}");
  });
  server.on("/api/settings/ui", HTTP_GET, [](AsyncWebServerRequest *r) {
    sendJson(r, "{\"accent\":\"" + (s_accent.length() ? s_accent : String("#4a8fcc")) + "\",\"default\":\"#4a8fcc\"}");
  });
  server.on("/api/settings/ui", HTTP_POST, [](AsyncWebServerRequest *r) {
    String c = formArg(r, "accent"); c.toLowerCase();
    if (c == "#4a8fcc" || c.isEmpty()) { s_accent = ""; uiPrefs.remove("accent"); }
    else if (!validColour(c)) { r->send(400, "text/plain", "Use a colour like #4395d1."); return; }
    else { s_accent = c; uiPrefs.putString("accent", c); }
    r->send(200, "text/plain", "ok");
  });
}

// ---- home-screen icon and app manifest ------------------------------------------
// The default icons are built in; Settings > Appearance can replace them with
// one picture (the browser makes a 512 px JPEG and a 180 px PNG), kept in LittleFS. The
// icons are also offered as "maskable": phones cut them to their own shape
// (circle, squircle...), so the picture should keep its subject in the middle
// 80% (the Settings preview shows the shapes).

static bool s_fs = false;
static String s_iconErr;
static File s_iconFile;
static AsyncWebServerRequest *s_iconReq = nullptr;   // the upload in progress
// s_iconVer (declared at the top) goes on the icon addresses in the manifest
// and the pages, so a phone adding the page to its home screen fetches the new
// picture instead of one it kept from before.
static void bumpIconVer() { s_iconVer++; uiPrefs.putUInt("iconv", s_iconVer); }
// A custom icon is two files: icon-512.jpg (Android wants a large icon for
// home-screen shortcuts; JPEG keeps it small) and icon-180.png (iPhones, and
// the small icon links).
static bool customIcon() { return s_fs && LittleFS.exists("/icon-512.jpg") && LittleFS.exists("/icon-180.png"); }

static void sendIcon(AsyncWebServerRequest *r, const char *file, const uint8_t *def, size_t len) {
  const bool jpg = String(file).endsWith(".jpg");
  AsyncWebServerResponse *res = customIcon()
      ? r->beginResponse(LittleFS, file, jpg ? "image/jpeg" : "image/png")
      : r->beginResponse(200, "image/png", def, len);
  res->addHeader("Cache-Control", "no-cache");
  r->send(res);
}

static String manifestJson() {
  const String v = String(s_iconVer);
  String j = "{\"name\":\"" APP_NAME "\",\"short_name\":\"" APP_NAME "\",\"start_url\":\"/\",\"display\":\"standalone\","
             "\"background_color\":\"#1e3c72\",\"theme_color\":\"#1e3c72\",\"icons\":[";
  if (customIcon())
    j += "{\"src\":\"/icon-512.jpg?v=" + v + "\",\"sizes\":\"512x512\",\"type\":\"image/jpeg\",\"purpose\":\"any\"},"
         "{\"src\":\"/icon-512.jpg?v=" + v + "\",\"sizes\":\"512x512\",\"type\":\"image/jpeg\",\"purpose\":\"maskable\"}";
  else
    j += "{\"src\":\"/icon-192.png?v=" + v + "\",\"sizes\":\"192x192\",\"type\":\"image/png\"},"
         "{\"src\":\"/icon-512.png?v=" + v + "\",\"sizes\":\"512x512\",\"type\":\"image/png\"},"
         "{\"src\":\"/icon-512.png?v=" + v + "\",\"sizes\":\"512x512\",\"type\":\"image/png\",\"purpose\":\"maskable\"}";
  return j + "]}";
}

static void addIconRoutes() {
  s_fs = LittleFS.begin(true);
  s_iconVer = uiPrefs.getUInt("iconv", 1);
  if (!s_fs) Serial.println("LittleFS not available: custom icon off");
  server.on("/icon-180.png", HTTP_GET, [](AsyncWebServerRequest *r) { sendIcon(r, "/icon-180.png", ICON_180, ICON_180_LEN); });
  server.on("/icon-192.png", HTTP_GET, [](AsyncWebServerRequest *r) { sendIcon(r, "/icon-180.png", ICON_192, ICON_192_LEN); });
  server.on("/icon-512.png", HTTP_GET, [](AsyncWebServerRequest *r) { sendIcon(r, "/icon-512.jpg", ICON_512, ICON_512_LEN); });
  server.on("/icon-512.jpg", HTTP_GET, [](AsyncWebServerRequest *r) {
    if (customIcon()) sendIcon(r, "/icon-512.jpg", nullptr, 0); else r->redirect("/icon-512.png");
  });
  // Browser tabs: the small built-in icons (a custom icon is for home screens).
  auto tab = [](AsyncWebServerRequest *r, const uint8_t *d, size_t n) {
    AsyncWebServerResponse *res = r->beginResponse(200, "image/png", d, n);
    res->addHeader("Cache-Control", "max-age=86400");
    r->send(res);
  };
  server.on("/tab-32.png", HTTP_GET, [tab](AsyncWebServerRequest *r) { tab(r, TAB_32, TAB_32_LEN); });
  server.on("/tab-48.png", HTTP_GET, [tab](AsyncWebServerRequest *r) { tab(r, TAB_48, TAB_48_LEN); });
  server.on("/favicon.ico", HTTP_GET, [tab](AsyncWebServerRequest *r) { tab(r, TAB_32, TAB_32_LEN); });
  server.on("/manifest.json", HTTP_GET, [](AsyncWebServerRequest *r) {
    AsyncWebServerResponse *res = r->beginResponse(200, "application/manifest+json", manifestJson());
    res->addHeader("Cache-Control", "no-cache");
    r->send(res);
  });
  server.on("/api/settings/icon/default", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (s_fs) for (const char *f : {"/icon-512.jpg", "/icon-180.png"}) LittleFS.remove(f);
    bumpIconVer();
    r->send(200, "text/plain", "ok");
  });
  // Upload: two files, icon-512.jpg and icon-180.png, in one form. The old
  // icon is removed first, so a failed upload leaves the built-in one.
  server.on("/api/settings/icon", HTTP_POST,
    [](AsyncWebServerRequest *r) {
      s_iconReq = nullptr;
      if (s_iconFile) s_iconFile.close();
      if (s_iconErr.length()) {
        if (s_fs) { LittleFS.remove("/icon-512.jpg"); LittleFS.remove("/icon-180.png"); }
        r->send(400, "text/plain", s_iconErr);
      }
      else if (!customIcon()) r->send(400, "text/plain", "Both icon sizes are needed.");
      else { bumpIconVer(); r->send(200, "text/plain", "ok"); }
    },
    [](AsyncWebServerRequest *r, const String &filename, size_t index, uint8_t *data, size_t len, bool final) {
      if (r != s_iconReq) {                          // first file of a new upload
        s_iconReq = r;
        s_iconErr = "";
        if (auth::roleOf(r) != auth::Role::Admin) s_iconErr = "Admin sign-in needed.";
        else if (!s_fs) s_iconErr = "No room for files on this device.";
        else for (const char *f : {"/icon-512.jpg", "/icon-180.png"}) LittleFS.remove(f);
      }
      if (s_iconErr.length()) return;                // the rest of a failed upload is ignored
      if (index == 0) {
        if (s_iconFile) s_iconFile.close();
        if (filename != "icon-512.jpg" && filename != "icon-180.png") s_iconErr = "Unexpected file " + filename;
        else if (!(s_iconFile = LittleFS.open("/" + filename, "w"))) s_iconErr = "Couldn't save " + filename;
        if (s_iconErr.length()) return;
      }
      if (index + len > 72 * 1024) { s_iconErr = "That picture makes too big a file. Try a simpler picture."; s_iconFile.close(); LittleFS.remove("/" + filename); return; }
      if (len && s_iconFile.write(data, len) != len) { s_iconErr = "Ran out of room saving " + filename; s_iconFile.close(); LittleFS.remove("/" + filename); return; }
      if (final) s_iconFile.close();
    });
}

// ---- backup / restore (admin) --------------------------------------------------
// The backup is one JSON file. Restore happens in the browser, which sends the
// file's parts back through the normal settings and preset APIs, plus
// /api/restore/secrets for the network and password entries.

static String backupJson(bool secrets) {
  String j = "{\"app\":\"" APP_NAME "\",\"format\":" + String(settings::SCHEMA);
  j += ",\"fw\":\"" FW_VERSION "\",\"host\":\"" + net::jsonEscape(net::hostname()) + "\"";
  j += ",\"settings\":" + presets::settingsJson();
  j += ",\"accent\":\"" + s_accent + "\"";
  j += ",\"deckMaxBright\":" + String(deck::maxBrightness()) + ",\"deckCorner\":" + String(deck::keyCorner());
  j += ",\"presets\":[";
  for (int n = 1; n <= presets::COUNT; n++) {
    const presets::Preset &s = presets::get(n);
    if (n > 1) j += ',';
    j += "{\"n\":" + String(n) + ",\"name\":\"" + net::jsonEscape(s.name) + "\",\"levels\":[";
    for (int i = 0; i < presets::CHANNELS; i++) { if (i) j += ','; j += String(s.level[i]); }
    j += "],\"fade\":" + (s.fadeDs == presets::FADE_DEFAULT ? String("null") : String(s.fadeDs / 10.0, 1));
    j += ",\"op\":" + String(s.operatorEdit ? "true" : "false") + ",\"house\":" + house::lookJson(n) + "}";
  }
  j += "]";
  j += ",\"house\":" + house::configJson(secrets);   // the lights' MQTT password only with the secrets
  if (secrets) {
    j += ",\"secrets\":{\"ssid\":\"" + net::jsonEscape(net::savedSsid()) + "\",\"pass\":\"" +
         net::jsonEscape(net::savedPass()) + "\",\"admin\":\"" + auth::adminHash() + "\",\"oper\":\"" +
         auth::operatorHash() + "\"}";
  }
  return j + "}";
}

static void addBackupRoutes() {
  server.on("/api/backup", HTTP_GET, [](AsyncWebServerRequest *r) {
    bool secrets = r->hasParam("secrets") && r->getParam("secrets")->value() == "1";
    AsyncWebServerResponse *res = r->beginResponse(200, "application/json", backupJson(secrets));
    res->addHeader("Content-Disposition", "attachment; filename=\"" + net::hostname() + "-backup.json\"");
    res->addHeader("Cache-Control", "no-store");
    r->send(res);
  });
  server.on("/api/restore/secrets", HTTP_POST, [](AsyncWebServerRequest *r) {
    String e;
    if (formArg(r, "admin").length()) e = auth::importHashes(formArg(r, "admin"), formArg(r, "oper"));
    if (e.length()) { r->send(400, "text/plain", e); return; }
    if (formArg(r, "host").length() && !net::setHostname(formArg(r, "host"))) {
      r->send(400, "text/plain", "The backup's device name isn't valid."); return;
    }
    // Wi-Fi last: joining may move the device to another network.
    if (formArg(r, "ssid").length()) net::requestConnect(formArg(r, "ssid"), formArg(r, "pass"));
    r->send(200, "text/plain", "ok");
  });
}

static void addPresetRoutes() {
  server.on("/restore.js", HTTP_GET, [](AsyncWebServerRequest *r) { sendProgmem(r, "text/javascript", RESTORE_JS, true); });
  server.on("/nav.js", HTTP_GET, [](AsyncWebServerRequest *r) { sendProgmem(r, "text/javascript", NAV_JS, true); });
  server.on("/faders.js", HTTP_GET, [](AsyncWebServerRequest *r) { sendProgmem(r, "text/javascript", FADERS_JS, true); });
  server.on("/lights", HTTP_GET, [](AsyncWebServerRequest *r) { sendProgmem(r, "text/html", PRESETS_PAGE, false); });
  server.on("/settings", HTTP_GET, [](AsyncWebServerRequest *r) { sendProgmem(r, "text/html", SETTINGS_PAGE, false); });
  server.on("/api/presets", HTTP_GET, [](AsyncWebServerRequest *r) {
    String j = presets::json(auth::roleOf(r));             // + the deck's key faces, so the page matches it
    j.remove(j.length() - 1);
    sendJson(r, j + ",\"faces\":" + deck::facesJson() + ",\"page\":" + String(deck::page()) + ",\"locked\":" + (deck::locked() ? "true" : "false") +
                ",\"hdev\":" + (house::enabled() ? house::devicesJson() : String("[]")) +
                ",\"hs\":" + (house::enabled() ? house::stateJson() : String("[]")) +
                ",\"hstep\":" + String(house::stepMs()) + "}");
  });
  server.on("/api/presets/recall", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (deck::locked() && auth::roleOf(r) != auth::Role::Admin) { r->send(423, "text/plain", "The deck is locked."); return; }
    presets::recall(intArg(r, "n", 0));
    sendJson(r, presets::json(auth::roleOf(r)));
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
    String e;
    if (intArg(r, "n", 0) == 1) {               // Off: only its house lights can change (admin)
      if (auth::roleOf(r) != auth::Role::Admin) e = "Only the admin can change preset 1 (Off).";
      else if (!r->hasParam("house", true)) e = "Preset 1 (Off) can't be changed.";
    } else e = presets::save(intArg(r, "n", 0), formArg(r, "name"), lv, fadeDs,
                             op.isEmpty() ? -1 : (op == "1"), auth::roleOf(r), zone.isEmpty() ? -1 : (zone == "1"));
    if (e.isEmpty() && r->hasParam("house", true)) e = house::saveLook(intArg(r, "n", 0), formArg(r, "house"));
    // "Save faders to a preset": the house lights set by what's playing go in too
    // (as holding a preset key on the deck does).
    if (e.isEmpty() && formArg(r, "stage") == "1" && (presets::combo() & ~2u))
      house::mergeInto(intArg(r, "n", 0), presets::combo() & ~2u);
    // Saved while previewed on stage: the stage now shows this preset.
    if (e.isEmpty() && formArg(r, "activate") == "1") presets::setActive(intArg(r, "n", 0));
    if (e.length()) r->send(400, "text/plain", e); else sendJson(r, presets::json(auth::roleOf(r)));
  });
  server.on("/api/presets/undo", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (deck::locked() && auth::roleOf(r) != auth::Role::Admin) { r->send(423, "text/plain", "The deck is locked."); return; }
    const String e = presets::undo(auth::roleOf(r), "on the web");
    if (e.length()) r->send(400, "text/plain", e); else sendJson(r, presets::json(auth::roleOf(r)));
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

static void addAuthRoutes() {
  server.on("/login", HTTP_GET, [](AsyncWebServerRequest *r) {
    if (!auth::adminSet()) redirect(r, "/setup"); else sendProgmem(r, "text/html", LOGIN_PAGE, false);
  });
  server.on("/setup", HTTP_GET, [](AsyncWebServerRequest *r) {
    if (auth::adminSet()) redirect(r, "/login"); else sendProgmem(r, "text/html", SETUP_PAGE, false);
  });
  server.on("/users", HTTP_GET, [](AsyncWebServerRequest *r) { sendProgmem(r, "text/html", USERS_PAGE, false); });
  server.on("/api/me", HTTP_GET, [](AsyncWebServerRequest *r) { sendJson(r, meJson(r)); });

  // Before /api/setup: a plain "/api/setup" handler also matches "/api/setup/...".
  server.on("/api/setup/restore", HTTP_POST, [](AsyncWebServerRequest *r) {
    AsyncWebServerResponse *res = r->beginResponse(200, "text/plain", "ok");
    String e = auth::setupFromBackup(formArg(r, "admin"), formArg(r, "oper"), res);
    if (e.length()) { delete res; r->send(400, "text/plain", e); } else r->send(res);
  });
  server.on("/api/setup", HTTP_POST, [](AsyncWebServerRequest *r) {
    AsyncWebServerResponse *res = r->beginResponse(200, "text/plain", "ok");
    String e = auth::setupAdmin(formArg(r, "pw"), res);
    if (e.length()) { delete res; r->send(400, "text/plain", e); } else r->send(res);
  });
  server.on("/api/login/approve", HTTP_POST, [](AsyncWebServerRequest *r) {
    String id, e = auth::approvalStart(id);
    if (e.length()) r->send(400, "text/plain", e); else sendJson(r, "{\"id\":\"" + id + "\"}");
  });
  server.on("/api/login/approve", HTTP_GET, [](AsyncWebServerRequest *r) {
    String id = r->hasParam("id") ? r->getParam("id")->value() : String();
    String cookie, st = auth::approvalPoll(id, cookie);
    AsyncWebServerResponse *res = r->beginResponse(200, "text/plain", st);
    res->addHeader("Cache-Control", "no-store");
    if (cookie.length()) res->addHeader("Set-Cookie", cookie);
    r->send(res);
  });
  // After /api/login/approve: a plain "/api/login" handler also matches "/api/login/...".
  server.on("/api/login", HTTP_POST, [](AsyncWebServerRequest *r) {
    auth::Role role = auth::Role::None;
    AsyncWebServerResponse *res = r->beginResponse(200, "text/plain", "ok");
    String e = auth::loginPassword(formArg(r, "pw"), res, role);
    if (e.length()) { delete res; r->send(400, "text/plain", e); return; }
    // Tell the page which role it got (an operator can't open admin pages).
    res->addHeader("X-Role", auth::roleName(role));
    r->send(res);
  });
  server.on("/api/logout", HTTP_POST, [](AsyncWebServerRequest *r) {
    AsyncWebServerResponse *res = r->beginResponse(200, "text/plain", "ok");
    auth::logout(r, res);
    r->send(res);
  });

  // Admin: users and sign-in settings
  server.on("/api/users/admin", HTTP_POST, [](AsyncWebServerRequest *r) {
    String e = auth::changeAdminPassword(formArg(r, "current"), formArg(r, "next"));
    if (e.length()) r->send(400, "text/plain", e); else r->send(200, "text/plain", "ok");
  });
  server.on("/api/users/operator", HTTP_POST, [](AsyncWebServerRequest *r) {
    String e = auth::setOperatorPassword(formArg(r, "pw"));
    if (e.length()) r->send(400, "text/plain", e); else r->send(200, "text/plain", "ok");
  });
  server.on("/api/users/factoryreset", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (formArg(r, "confirm") != "RESET") { r->send(400, "text/plain", "Type RESET to confirm."); return; }
    r->send(200, "text/plain", "ok");
    s_factoryResetAt = millis() + 1500;   // after the reply has gone out
  });
  server.on("/api/users/signoutall", HTTP_POST, [](AsyncWebServerRequest *r) {
    auth::signOutAll();
    r->send(200, "text/plain", "ok");
  });
}

void begin() {
  // Diagnostic: log every request while the setup hotspot is up
  // (build with -DCAPTIVE_DIAG=1 to enable)
  server.addMiddleware([](AsyncWebServerRequest *r, ArMiddlewareNext next) {
    if (CAPTIVE_DIAG && net::mode() == net::Mode::Hotspot) {
      String ua = r->hasHeader("User-Agent") ? r->getHeader("User-Agent")->value() : String("-");
      if (ua.length() > 70) ua = ua.substring(0, 70) + "...";
      String accept = r->hasHeader("Accept") ? r->getHeader("Accept")->value() : String("-");
      if (accept.length() > 40) accept = accept.substring(0, 40) + "...";
      Serial.printf("[%7.1fs] http: %s %s%s from %s [%s] accept=%s\r\n", millis() / 1000.0,
                    r->methodToString(), r->host().c_str(), r->url().c_str(),
                    r->client()->remoteIP().toString().c_str(), ua.c_str(), accept.c_str());
    }
    next();
  });
  server.addMiddleware(guard);
  addAuthRoutes();
  addDmxRoutes();
  addPresetRoutes();
  addAppearanceRoutes();
  addIconRoutes();
  addBackupRoutes();

  for (const char *path : PROBE_PATHS) {
    server.on(path, HTTP_ANY, [](AsyncWebServerRequest *r) {
      if (net::mode() == net::Mode::Hotspot) redirectToPortal(r);
      else r->send(404, "text/plain", "Not found");
    });
  }

  server.on("/", HTTP_GET, [](AsyncWebServerRequest *r) {
    // RFC 8908 Captive Portal API: the hotspot's DHCP announces http://<ip>/
    // as the API address, and Android/iOS fetch it asking for
    // application/captive+json. Tell them sign-in is needed and where.
    if (net::mode() == net::Mode::Hotspot && r->hasHeader("Accept") &&
        r->getHeader("Accept")->value().indexOf("captive+json") >= 0) {
      String j = "{\"captive\":true,\"user-portal-url\":\"http://" + net::ip().toString() + "/\"}";
      AsyncWebServerResponse *res = r->beginResponse(200, "application/captive+json", j);
      res->addHeader("Cache-Control", "private, no-store");
      r->send(res);
      if (CAPTIVE_DIAG) Serial.printf("[%7.1fs] http: answered captive-portal API -> %s\r\n", millis() / 1000.0, j.c_str());
      return;
    }
    sendProgmem(r, "text/html", PRESETS_PAGE, false);
  });
  server.on("/network", HTTP_GET, [](AsyncWebServerRequest *r) { sendProgmem(r, "text/html", NETWORK_PAGE, false); });
  server.on("/touch.css", HTTP_GET, [](AsyncWebServerRequest *r) { sendProgmem(r, "text/css", TOUCH_CSS, true); });

  server.on("/update", HTTP_GET, [](AsyncWebServerRequest *r) { sendProgmem(r, "text/html", FIRMWARE_PAGE, false); });
  server.on("/api/fw", HTTP_GET, [](AsyncWebServerRequest *r) {
    AsyncWebServerResponse *res = r->beginResponse(200, "application/json", ota::infoJson());
    res->addHeader("Cache-Control", "no-store");
    r->send(res);
  });
  server.on("/api/fw/rollback", HTTP_POST, [](AsyncWebServerRequest *r) {
    String e = ota::rollBackNow();
    if (e.isEmpty()) r->send(200, "text/plain", "ok");
    else r->send(400, "text/plain", e);
  });
  // Firmware upload: the body arrives in chunks via the upload callback;
  // the request callback runs once at the end and sends the verdict.
  server.on("/api/fw/upload", HTTP_POST,
    [](AsyncWebServerRequest *r) {
      if (s_uploadError.length()) {
        r->send(400, "text/plain", s_uploadError);
      } else if (!s_uploadDone) {
        r->send(400, "text/plain", "No firmware file received.");
      } else {
        r->send(200, "text/plain", "ok");
        ota::scheduleRestart();
      }
    },
    [](AsyncWebServerRequest *r, const String &filename, size_t index, uint8_t *data, size_t len, bool final) {
      if (index == 0) {
        s_uploadDone = false;
        // Upload chunks can arrive before the access check runs, so check here too.
        s_uploadError = auth::roleOf(r) == auth::Role::Admin
            ? ota::uploadStart(filename, r->contentLength())
            : String("Admin sign-in needed.");
      }
      if (s_uploadError.length()) return;            // ignore the rest of a rejected file
      if (len) s_uploadError = ota::uploadChunk(data, len, index);
      if (s_uploadError.isEmpty() && final) {
        s_uploadError = ota::uploadFinish();
        s_uploadDone = s_uploadError.isEmpty();
      }
      if (s_uploadError.length()) ota::uploadAbort();
    });

  server.on("/api/status", HTTP_GET, [](AsyncWebServerRequest *r) {
    r->send(200, "application/json", statusJson());
  });
  server.on("/api/scan", HTTP_GET, [](AsyncWebServerRequest *r) {
    r->send(200, "application/json", net::scanJson());
  });

  server.on("/api/wifi", HTTP_POST, [](AsyncWebServerRequest *r) {
    String ssid = formArg(r, "ssid"); ssid.trim();
    String pass = formArg(r, "pass");
    if (ssid.isEmpty() || ssid.length() > 32) { r->send(400, "text/plain", "Network name must be 1-32 characters."); return; }
    if (pass.length() && (pass.length() < 8 || pass.length() > 63)) {
      r->send(400, "text/plain", "Wi-Fi passwords are 8-63 characters (or blank for an open network)."); return;
    }
    net::requestConnect(ssid, pass);
    r->send(200, "text/plain", "ok");
  });
  server.on("/api/hostname", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (net::setHostname(formArg(r, "name"))) r->send(200, "text/plain", "ok");
    else r->send(400, "text/plain", "Use 1-32 letters, numbers or dashes (not at the start or end).");
  });
  server.on("/api/forget", HTTP_POST, [](AsyncWebServerRequest *r) {
    net::requestForget();
    r->send(200, "text/plain", "ok");
  });

  // Captive portal: in hotspot mode, anything else (phone "is there internet?"
  // checks, typed URLs) gets redirected to the home page.
  server.onNotFound([](AsyncWebServerRequest *r) {
    if (net::mode() == net::Mode::Hotspot) {
      redirectToPortal(r);
    } else {
      r->send(404, "text/plain", "Not found");
    }
  });

  server.begin();
  s_started = true;
  Serial.printf("[%7.1fs] web: server started on port 80\r\n", millis() / 1000.0);
}

}  // namespace web
