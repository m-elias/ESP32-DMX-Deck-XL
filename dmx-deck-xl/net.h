// ESP32-DMX-Deck-XL — Wi-Fi manager (station + fallback hotspot)
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app_config.h"
#include <Arduino.h>

namespace net {

enum class Mode : uint8_t {
  Connecting,   // trying the saved network (station only)
  Connected,    // joined the saved network
  Hotspot       // fallback access point up (still retrying the saved network)
};

constexpr const char *DEFAULT_HOSTNAME = APP_HOSTNAME;

void begin();
void loop();

Mode mode();
const char *modeName();
String hostname();
String savedSsid();
String savedPass();       // for backups only
String hotspotSsid();
IPAddress ip();          // station IP when connected, else hotspot IP
int rssi();              // station signal, 0 if not connected
int hotspotClosesIn();   // seconds until the hotspot closes after joining, -1 if not counting down

// Requests from the web UI. They are applied in loop(), not in the web
// server's task, so the HTTP reply can go out before Wi-Fi changes.
void requestConnect(const String &ssid, const String &pass);  // empty pass + same SSID keeps the saved pass
void requestForget();
bool setHostname(const String &name);  // validates; returns false if invalid

// Scan helper for the UI: returns JSON {"scanning":true} or {"networks":[...]}
String scanJson();

String jsonEscape(const String &s);

}  // namespace net
