// ESP32-DMX-Deck-XL — Wi-Fi manager (station + fallback hotspot)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Behaviour:
//  - Saved network? Join it. Not joined within 30 s -> start a hotspot
//    (AP+STA) so a phone can reach the setup page.
//  - Lost the network for 30 s while connected -> hotspot again.
//  - In hotspot mode the saved network is retried every 60 s, but only while
//    nobody is connected to the hotspot (retrying can move the radio channel
//    and drop hotspot clients).
//  - Once the saved network is joined, the hotspot shuts down right away if
//    it's empty, or after HOTSPOT_CLOSE_MS if a phone is still on it (phones
//    often stay on a no-internet network until it disappears).
//  - A DNS server answers every name with the hotspot IP, so phones show the
//    setup page automatically (captive portal).
//  - Strongest access point: when several APs share the network name, join
//    the strongest. While connected, if the signal is below "Good", scan
//    every minute and move to an AP that is clearly stronger (roaming; the
//    ESP32 doesn't do this on its own).

#include "net.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include "captive_dns.h"
#include <Preferences.h>
#include <esp_mac.h>
#include <esp_wifi.h>

namespace net {

static constexpr uint32_t CONNECT_TIMEOUT_MS  = 30000;
static constexpr uint32_t LOST_TIMEOUT_MS     = 30000;
static constexpr uint32_t HOTSPOT_RETRY_MS    = 60000;
static constexpr uint32_t HOTSPOT_CLOSE_MS    = 60000;
static constexpr uint32_t LOST_REJOIN_MS      = 10000;   // lost this long: rejoin, picking the strongest AP
static constexpr uint32_t ROAM_FIRST_MS       = 15000;   // first roaming check after connecting
static constexpr uint32_t ROAM_EVERY_MS       = 60000;   // then this often, while the signal is weak
static constexpr int      ROAM_BELOW_DBM      = -67;     // only look for a better AP below this
static constexpr int      ROAM_GAIN_DB        = 10;      // move only if the other AP is this much stronger
static const IPAddress    HOTSPOT_IP(192, 168, 4, 1);

static Preferences prefs;
static Mode        s_mode = Mode::Connecting;
static String      s_ssid, s_pass, s_host;
static uint32_t    s_stateSince = 0;     // when the current mode started
static uint32_t    s_lostSince  = 0;     // when a connected link dropped (0 = not lost)
static uint32_t    s_lastRetry  = 0;
static bool        s_hotspotUp  = false;
static bool        s_mdnsUp     = false;
static uint32_t    s_closeAt    = 0;     // hotspot close deadline after joining (0 = none)
static bool        s_rejoined   = false; // already rejoined during this outage
static uint32_t    s_nextRoam   = 0;     // next roaming check (millis)
static volatile bool s_roamScan = false; // a roaming scan is running (not a web-page scan)

// pending requests from the web task
static volatile bool s_pendingConnect = false, s_pendingForget = false, s_pendingHost = false;
static String        s_newSsid, s_newPass, s_newHost;

static void logf(const char *fmt, ...) {
  char buf[160];
  va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
  Serial.printf("[%7.1fs] wifi: %s\r\n", millis() / 1000.0, buf);
}

static void startMdns() {
  if (s_mdnsUp) MDNS.end();
  s_mdnsUp = MDNS.begin(s_host.c_str());
  if (s_mdnsUp) {
    MDNS.addService("http", "tcp", 80);
    MDNS.addService("mqtt", "tcp", 1883);   // house lights
    logf("mDNS: http://%s.local", s_host.c_str());
  } else {
    logf("mDNS failed to start");
  }
}

static void startHotspot() {
  if (s_hotspotUp) return;
  WiFi.mode(s_ssid.length() ? WIFI_AP_STA : WIFI_AP);
  // Hand out our own IP as the DNS server. Without the last argument the
  // core offers no DNS at all, so phones can't look up their "is there
  // internet?" check address and never show the sign-in pop-up.
  WiFi.softAPConfig(HOTSPOT_IP, HOTSPOT_IP, IPAddress(255, 255, 255, 0),
                    IPAddress((uint32_t)0), HOTSPOT_IP);
  const String apName = hotspotSsid();
  // Open network (easy first-time setup). With no saved network we pin it to
  // channel 1; in AP+STA mode the channel follows the saved network's.
  if (!WiFi.softAP(apName.c_str(), nullptr, 1)) {
    logf("ERROR: hotspot \"%s\" failed to start", apName.c_str());
  }
  // Most compatible radio settings for older laptop adapters: 20 MHz, b/g/n.
  esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW20);
  esp_wifi_set_protocol(WIFI_IF_AP, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N);
  // Note: we deliberately do NOT announce a captive-portal URL in DHCP
  // (RFC 8910, WiFi.AP.enableDhcpCaptivePortal()). On Android 17 that made
  // the phone probe http://192.168.4.1/ instead of its usual generate_204
  // check, and it then reported "no internet" with no sign-in prompt.
  captive_dns::start(HOTSPOT_IP);
  s_hotspotUp = true;
  s_mode = Mode::Hotspot;
  s_stateSince = s_lastRetry = millis();
  startMdns();
  logf("hotspot up: \"%s\" (open, channel %d) at http://%s/",
       apName.c_str(), WiFi.channel(), HOTSPOT_IP.toString().c_str());
}

static void stopHotspot() {
  s_closeAt = 0;
  if (!s_hotspotUp) return;
  captive_dns::stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  s_hotspotUp = false;
  logf("hotspot down");
}

static void startStation() {
  WiFi.setHostname(s_host.c_str());
  if (!s_hotspotUp) WiFi.mode(WIFI_STA);
  WiFi.disconnect(false, false);
  // Scan every channel and join the strongest access point with this name
  // (the default joins the first one found, which may be a distant one).
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  WiFi.begin(s_ssid.c_str(), s_pass.c_str());
  logf("joining \"%s\"", s_ssid.c_str());
}

void begin() {
  prefs.begin("net", false);
  s_ssid = prefs.getString("ssid", "");
  s_pass = prefs.getString("pass", "");
  s_host = prefs.getString("host", DEFAULT_HOSTNAME);

  WiFi.persistent(false);          // we keep credentials in our own prefs
  // No Wi-Fi power saving: in modem-sleep the radio only wakes every few
  // beacons, which made the first page load after a pause lag. The device
  // is mains powered, so the extra ~20 mA doesn't matter.
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.setHostname(s_host.c_str());

  if (s_ssid.isEmpty()) {
    logf("no saved network");
    startHotspot();
  } else {
    s_mode = Mode::Connecting;
    s_stateSince = millis();
    startStation();
  }
}

static void applyPending() {
  if (s_pendingHost) {
    s_pendingHost = false;
    s_host = s_newHost;
    prefs.putString("host", s_host);
    WiFi.setHostname(s_host.c_str());
    startMdns();
  }
  if (s_pendingForget) {
    s_pendingForget = false;
    prefs.remove("ssid"); prefs.remove("pass");
    s_ssid = ""; s_pass = "";
    WiFi.disconnect(false, true);
    logf("saved network forgotten");
    startHotspot();
  }
  if (s_pendingConnect) {
    s_pendingConnect = false;
    if (s_newPass.isEmpty() && s_newSsid == s_ssid) s_newPass = s_pass;  // keep saved password
    s_ssid = s_newSsid; s_pass = s_newPass;
    prefs.putString("ssid", s_ssid);
    prefs.putString("pass", s_pass);
    if (s_hotspotUp) WiFi.mode(WIFI_AP_STA);
    startStation();
    s_lastRetry = millis();
    if (!s_hotspotUp) { s_mode = Mode::Connecting; s_stateSince = millis(); }
  }
}

// While connected with a below-"Good" signal, look for a clearly stronger AP
// with the same network name and move to it.
static void roamCheck(uint32_t now) {
  if (s_roamScan) {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;
    s_roamScan = false;
    if (n < 0) return;                       // a web-page scan took the results
    const int cur = WiFi.RSSI();
    const String curB = WiFi.BSSIDstr();
    int best = -1;
    for (int i = 0; i < n; i++) {
      if (WiFi.SSID(i) != s_ssid || WiFi.BSSIDstr(i) == curB) continue;
      if (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best)) best = i;
    }
    if (best >= 0 && WiFi.RSSI(best) >= cur + ROAM_GAIN_DB) {
      uint8_t bssid[6]; memcpy(bssid, WiFi.BSSID(best), 6);
      const int ch = WiFi.channel(best);
      logf("roaming: %s (%d dBm) -> %s ch %d (%d dBm)", curB.c_str(), cur,
           WiFi.BSSIDstr(best).c_str(), ch, WiFi.RSSI(best));
      WiFi.scanDelete();
      WiFi.begin(s_ssid.c_str(), s_pass.c_str(), ch, bssid);
    } else {
      WiFi.scanDelete();
    }
    s_nextRoam = now + ROAM_EVERY_MS;
    return;
  }
  if ((int32_t)(now - s_nextRoam) < 0) return;
  s_nextRoam = now + ROAM_EVERY_MS;
  if (WiFi.RSSI() >= ROAM_BELOW_DBM) return;  // signal is fine
  if (WiFi.scanComplete() == WIFI_SCAN_RUNNING) return;   // a web-page scan is running
  s_roamScan = WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;
}

void loop() {
  applyPending();
  const uint32_t now = millis();
  const bool linked = WiFi.status() == WL_CONNECTED;


  switch (s_mode) {
    case Mode::Connecting:
      if (linked) {
        s_mode = Mode::Connected; s_stateSince = now; s_lostSince = 0;
        logf("connected to \"%s\" via %s ch %d, IP %s, signal %d dBm",
             s_ssid.c_str(), WiFi.BSSIDstr().c_str(), WiFi.channel(),
             WiFi.localIP().toString().c_str(), WiFi.RSSI());
        s_nextRoam = now + ROAM_FIRST_MS;
        startMdns();
      } else if (now - s_stateSince > CONNECT_TIMEOUT_MS) {
        logf("could not join \"%s\" within %lus", s_ssid.c_str(), CONNECT_TIMEOUT_MS / 1000);
        startHotspot();
      }
      break;

    case Mode::Connected:
      if (linked) {
        if (s_lostSince) {
          logf("link back via %s ch %d, signal %d dBm", WiFi.BSSIDstr().c_str(), WiFi.channel(), WiFi.RSSI());
          s_lostSince = 0; s_nextRoam = now + ROAM_FIRST_MS;
        }
        roamCheck(now);
      } else {
        if (!s_lostSince) { s_lostSince = now; s_rejoined = false; logf("link lost, waiting for auto-reconnect"); }
        else if (!s_rejoined && now - s_lostSince > LOST_REJOIN_MS) {
          // Auto-reconnect retries the same AP; a fresh join picks the strongest
          // one still on the air (and drops any AP chosen by roaming).
          s_rejoined = true;
          logf("still lost; rejoining \"%s\" via the strongest access point", s_ssid.c_str());
          startStation();
        }
        else if (now - s_lostSince > LOST_TIMEOUT_MS) { s_lostSince = 0; startHotspot(); }
      }
      break;

    case Mode::Hotspot:
      if (s_ssid.length() && linked) {
        const bool empty = WiFi.softAPgetStationNum() == 0;
        if (!empty && !s_closeAt) {
          s_closeAt = now + HOTSPOT_CLOSE_MS;
          logf("joined \"%s\" (IP %s); hotspot closes in %lus",
               s_ssid.c_str(), WiFi.localIP().toString().c_str(), HOTSPOT_CLOSE_MS / 1000);
        }
        if (empty || (s_closeAt && (int32_t)(now - s_closeAt) >= 0)) {
          stopHotspot();
          s_mode = Mode::Connected; s_stateSince = now;
          logf("connected to \"%s\", IP %s", s_ssid.c_str(), WiFi.localIP().toString().c_str());
          startMdns();
        }
      } else if (s_closeAt) {
        s_closeAt = 0;   // lost the network again before closing; keep the hotspot
        logf("lost \"%s\" before hotspot closed; keeping hotspot", s_ssid.c_str());
      } else if (s_ssid.length() && WiFi.softAPgetStationNum() == 0 &&
                 now - s_lastRetry > HOTSPOT_RETRY_MS) {
        s_lastRetry = now;
        logf("retrying \"%s\" (hotspot empty)", s_ssid.c_str());
        startStation();
      }
      break;
  }
}

Mode mode() { return s_mode; }
const char *modeName() {
  switch (s_mode) {
    case Mode::Connecting: return "connecting";
    case Mode::Connected:  return "connected";
    default:               return "hotspot";
  }
}
String hostname()  { return s_host; }
String savedSsid() { return s_ssid; }
String hotspotSsid() {
  // Factory MAC from the chip's eFuse: always valid, regardless of radio mode.
  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char buf[24]; snprintf(buf, sizeof(buf), APP_HOTSPOT_PREFIX "%02X%02X", mac[4], mac[5]);
  return buf;
}
IPAddress ip() { return WiFi.status() == WL_CONNECTED ? WiFi.localIP() : HOTSPOT_IP; }
int rssi() { return WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0; }
int hotspotClosesIn() {
  if (!s_closeAt) return -1;
  int32_t ms = (int32_t)(s_closeAt - millis());
  return ms > 0 ? (ms + 999) / 1000 : 0;
}

void requestConnect(const String &ssid, const String &pass) {
  s_newSsid = ssid; s_newPass = pass; s_pendingConnect = true;
}
void requestForget() { s_pendingForget = true; }
String savedPass() { return s_pass; }

bool setHostname(const String &name) {
  if (name.length() < 1 || name.length() > 32) return false;
  for (char c : name) {
    if (!(isalnum((unsigned char)c) || c == '-')) return false;
  }
  if (name[0] == '-' || name[name.length() - 1] == '-') return false;
  s_newHost = name; s_newHost.toLowerCase(); s_pendingHost = true;
  return true;
}

String jsonEscape(const String &s) {
  String o; o.reserve(s.length() + 8);
  for (char c : s) {
    switch (c) {
      case '"':  o += "\\\""; break;
      case '\\': o += "\\\\"; break;
      case '\n': o += "\\n";  break;
      case '\r': o += "\\r";  break;
      case '\t': o += "\\t";  break;
      default:
        if ((uint8_t)c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
        else o += c;
    }
  }
  return o;
}

String scanJson() {
  if (s_roamScan) return "{\"scanning\":true}";   // roaming check in progress; results next time
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_FAILED) {             // not started yet
    // In hotspot mode the radio may be busy trying the saved network, and it
    // can't scan while joining: stop that attempt (the hotspot stays up; the
    // background retry starts again later).
    if (s_hotspotUp && !WiFi.isConnected()) WiFi.disconnect(false);
    if (WiFi.scanNetworks(true) == WIFI_SCAN_FAILED) {
      logf("scan refused by the radio");
      return "{\"error\":\"The device couldn't scan just now. Try again in a few seconds.\"}";
    }
    return "{\"scanning\":true}";
  }
  if (n == WIFI_SCAN_RUNNING) return "{\"scanning\":true}";

  // de-duplicate by SSID, keep strongest
  String out = "{\"networks\":[";
  bool first = true;
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;
    bool dup = false;
    int aps = 0;
    for (int j = 0; j < n; j++) if (WiFi.SSID(j) == ssid) aps++;
    for (int j = 0; j < n; j++) {
      if (j != i && WiFi.SSID(j) == ssid &&
          (WiFi.RSSI(j) > WiFi.RSSI(i) || (WiFi.RSSI(j) == WiFi.RSSI(i) && j < i))) { dup = true; break; }
    }
    if (dup) continue;
    if (!first) out += ',';
    first = false;
    out += "{\"ssid\":\"" + jsonEscape(ssid) + "\",\"rssi\":" + String(WiFi.RSSI(i)) +
           ",\"ch\":" + String(WiFi.channel(i)) + ",\"aps\":" + String(aps) +
           ",\"open\":" + (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false") + "}";
  }
  out += "]}";
  WiFi.scanDelete();
  return out;
}

}  // namespace net
