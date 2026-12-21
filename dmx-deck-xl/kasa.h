// ESP32-DMX-Deck-XL — TP-Link Kasa "SMART" switches over KLAP v2 (e.g. HS200 hardware 5.26)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Local control with the TP-Link account's login (no cloud at run time). Only the
// login's hash is kept (sha256(sha1(email) + sha1(password))), never the password.
// Blocking calls with short timeouts: run them from a task of their own.
#pragma once
#include <Arduino.h>
#include "kasa_crypto.h"

namespace kasa {

struct Conn {
  String   host;                        // IP address
  bool     ready = false;               // handshake done
  klap::Session s;
  String   cookie;                      // "TP_SESSIONID=..."
  uint32_t expiresAt = 0;               // millis()
  void reset() { ready = false; cookie = ""; }
};

// Read "device_on". Returns false if the switch didn't answer or refused the login
// (err says which, for the log).
bool getOn(Conn &c, const uint8_t auth[32], bool &on, String &err);
// Switch on/off.
bool setOn(Conn &c, const uint8_t auth[32], bool on, String &err);

// "E4:43:CF:2A:C9:AC" from any common way of writing a MAC address, or "" if it isn't one.
String normMac(const String &s);

// Broadcast a discovery query and collect answers for waitMs. Returns how many
// switches answered.
struct Found { String mac, ip, model; };
int discover(Found *out, int max, uint32_t waitMs);

}  // namespace kasa
