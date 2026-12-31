// ESP32-DMX-Deck-XL — the ESP32-P4 board's separate Wi-Fi chip (ESP32-C6): its
// firmware version, and updating it from the Update page.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The P4 has no Wi-Fi of its own. The C6 beside it runs Espressif's ESP-Hosted, which
// must match the release the Arduino core was built with; boards ship with a much older
// one (it doesn't even answer the version question), and Wi-Fi is then unreliable or dead.
// Update: over Ethernet only, on request only. The file is downloaded whole into the extra
// memory and checked against a known SHA-256 before the chip is touched.
#pragma once
#include <Arduino.h>

namespace wifichip {
String json();            // what the Update page's card shows
String check();           // ask the chip its version (in the background); "" = started
String update();          // download, check, write, restart (in the background); "" = started
bool updating();          // from the download to the restart
bool writing();           // the chip is being written: leave Wi-Fi alone (skip webui::loop())
}
