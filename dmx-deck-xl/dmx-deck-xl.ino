// ESP32-DMX-Deck-XL — Stage 2a POC: DMX output with a web test page
// Builds on Stage 1 (Wi-Fi, firmware updates over Wi-Fi, sign-in).
// Copyright (C) 2026 Matt Elias
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Stage 3 test plan (Feather S3 on the shield, 5 V into the shield's
// terminal, Stream Deck MK.2 in the S3's USB-C port; no computer on USB):
//  1. Power up: ~2 s later the deck lights with the 15 keys (presets, Master,
//     Deck, Fade, Lock, Status), right way up. DMX Test page > Stream Deck
//     card: connected, model, serial, firmware, time for all 15 keys.
//  2. Each key: "Keys held" shows its number while held; presses count up.
//  3. Preset keys recall presets (green on the deck and the Presets page).
//     Master -/+ and Fade change the key text on both.
//  4. Deck -/+ (on the deck or the Presets page) change the brightness;
//     it's kept after a restart.
//  5. Console on: preset keys grey out, Status shows CONSOLE; presses do
//     nothing. Console off: HELD, preset keys blink.
//  6. Unplug and replug the deck: "not connected", then back with all keys.
//  7. Wi-Fi off (router unplugged): the deck keeps working.
//
// Stage 2c/2d test plan (console on the DMX line; a light on it too if possible):
//  1. Console off: Mode "Presets" ~33 frames/s; presets work.
//  2. Console on: within ~0.1 s Mode "Console", the deck page greys, Status
//     shows CONSOLE, input bars follow the console. No flicker on the light.
//  3. Console off/unplugged: after 1 s back to Presets, holding the
//     console's look (HELD), preset keys blink twice. Tap a preset: normal.
//  4. Restart the device with the console already on: it never sends
//     (listens 1 s first, then Console).
//  5. Repeat power/unplug cycles: at most one blip at each hand-over.
//
// Stage 2b test plan (a console on the DMX line; Output OFF):
//  1. DMX Test > DMX input: Signal "receiving", ~20-44 frames/s, channels
//     per frame shown (a 512-channel console shows 512).
//  2. Move console faders: the 16 input bars follow. Errors stay ~0.
//  3. Unplug / switch off the console: "lost N s ago"; levels hold.
//  4. No signal at all: the console may not be sending DMX512.
//
// Stage 2a test plan (DMX shield fitted; light on the DMX output):
//  1. Admin > DMX Test. Output shows OFF after every start-up.
//  2. Set "First channel" to the light's DMX address. Switch output ON:
//     about 40 frames/s shown.
//  3. Move sliders: the light follows. For lights with a master dimmer
//     channel, raise that first.
//  4. Channel walk: each of the 16 channels goes to full in turn (2 s each)
//     on top of the slider levels.
//  5. All full / All off. Output OFF: the light holds or blacks out (fixture
//     dependent) and the device stops driving the DMX line.
//  6. Wi-Fi scan / page reloads / router off while output is ON: no flicker.
//  Church: first channel 1, walk all 16 dimmer channels against the list.
//
// Stage 1c test plan:
//  1. USB-flash the .merged.bin (full reset). Join the hotspot: every page
//     leads to "Create the admin password"; then the Network page.
//  2. Sign out: pages need sign-in again. Wrong password 5 times: paused 30 s.
//  3. Users page: set an operator password; sign in with it on another
//     device: status only, no Network/Firmware/Users. Remove it again.
//  4. "Ask for approval" on the sign-in page: LED flashes fast; a short press
//     of BOOT signs that device in as operator. No press in 60 s: refused.
//  5. Restart / power-cycle: signed-in devices stay signed in.
//  6. "Sign out all devices": everyone, this device included, is signed out.
//  7. "Status visible without sign-in": status page shows without signing in.
//  8. Hold BOOT 10 s (LED solid, then fast blink) and let go: passwords
//     cleared, everyone signed out, Wi-Fi kept; the page asks for a new
//     admin password.
//  9. Keep holding to 30 s instead: every setting erased (passwords are not
//     cleared first), restarts with the open setup hotspot. Same from the
//     Users page "Factory reset" button.
// 10. An OTA update keeps passwords and sign-ins.
//
// Stage 1b test plan:
//  1. Flash this over USB once. Firmware page shows the version, "Confirmed"
//     after 30 s, and no previous version yet.
//  2. Upload a newer .bin: progress bar, restart, page shows the new version;
//     "New: confirming…" turns to "Confirmed" after 30 s.
//  3. Upload a crash-test build (built with -DOTA_TEST_CRASH): it crashes
//     ~10 s after starting, the bootloader rolls back, and the page reports
//     the old version with the crash build marked "failed to start".
//  4. Upload a non-firmware file / a .merged.bin / a file from another board:
//     rejected with a clear message, nothing changes.
//  5. "Switch back" button restarts into the previous version.
//
// Stage 1a test plan:
//  1. Fresh board (no saved network): hotspot "DMX-Deck-XL-XXXX" appears
//     (open, no password). Join it; the setup page should pop up, or
//     open http://192.168.4.1/
//  2. Network page: Scan, pick your Wi-Fi, enter the password, Save & connect.
//     Rejoin your phone to that Wi-Fi and open http://dmx-deck-xl.local/
//  3. Enter a wrong password: after ~30 s the hotspot comes back.
//  4. Fix the password from the hotspot; the device joins and the hotspot
//     shuts down once your phone leaves it.
//  5. Power-cycle: it rejoins the saved network on its own.
//
// LED: solid = approve (BOOT) button held, fast blink = held past 10 s
//      (let go = clear passwords; keep holding to 30 s = full reset), long-on flicker = sign-in waiting
//      for approval, fast blink = joining, short blip every 2 s = connected,
//      double blink = setup hotspot.

#include <Arduino.h>
#include "board.h"
#include "app_config.h"
#include "web.h"
#include "settings.h"
#include "users.h"
#include "memwatch.h"
#include "src/webui/webui.h"   // shared network, sign-in, updates and pages (esp-webui-core)
#include "src/webui/net.h"
#include "dmx.h"
#include "presets.h"
#include "deck.h"
#include "house.h"
#include "wifichip.h"

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif
#ifndef LED_BUILTIN
#define LED_BUILTIN 13
#endif

static void updateLed() {
  const uint32_t t = millis();
  bool on;
  switch (auth::buttonStage()) {
    case 1: digitalWrite(LED_BUILTIN, HIGH); return;                  // BOOT held
    case 2: digitalWrite(LED_BUILTIN, (t / 80) % 2); return;          // past 10 s: keep holding for full reset
  }
  if (auth::approvalPending()) { digitalWrite(LED_BUILTIN, (t % 500) < 400); return; }  // waiting for approval
  switch (net::mode()) {
    case net::Mode::Connecting: on = (t / 100) % 2; break;                          // fast blink
    case net::Mode::Connected:  on = (t % 2000) < 60; break;                        // heartbeat
    default: { uint32_t p = t % 1500; on = p < 100 || (p >= 250 && p < 350); }      // double blink
  }
  digitalWrite(LED_BUILTIN, on);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  // No waiting for a USB serial monitor: on the S3 the USB port is the deck's,
  // and waiting here held up the lights and the deck by over 3 s.
  Serial.print("\r\n========================================\r\n");
  Serial.printf(" " APP_BANNER "  |  Stage 2d: DMX with console hand-off\r\n Firmware: %s\r\n", FW_VERSION);
  Serial.print("========================================\r\n");

  settings::begin();
  dmx::begin();                   // first: output off, line released
  users::begin();                 // the operator account
  presets::begin();
  deck::begin();                  // ESP32-S3: Stream Deck over USB host
  webui::begin();                 // firmware-update checks, sign-in, network
  web::begin();                   // the Deck's own pages and APIs
  webui::start();                 // the shared pages and APIs, then the server
  house::begin();                 // house lights: MQTT broker for the wall dimmers/switches
}

void loop() {
  if (!wifichip::writing()) webui::loop();   // no Wi-Fi calls while its chip is being written
  web::loop();
  memwatch::loop(web::livePages());
  presets::loop();
  house::loop();
  updateLed();

#ifdef OTA_TEST_CRASH
  // Rollback test build: crash 10 s after boot, before the 30 s confirmation.
  if (millis() > 10000) {
    Serial.print("\r\n*** OTA_TEST_CRASH: crashing on purpose to test rollback ***\r\n");
    Serial.flush();
    abort();
  }
#endif

  static uint32_t lastBeat = 0;
  if (millis() - lastBeat >= 30000) {
    lastBeat = millis();
    // Open live pages too: a page that stops reading (a phone asleep) used to queue
    // updates until memory ran out.
    Serial.printf("[%7.1fs] status: %s, %s, heap %lu KB (low %lu KB), %d live page(s)\r\n", millis() / 1000.0,
                  net::modeName(), net::ip().toString().c_str(),
                  (unsigned long)(webui::memFree() / 1024), (unsigned long)(webui::memLowest() / 1024),
                  web::livePages());
  }
  delay(2);
}
