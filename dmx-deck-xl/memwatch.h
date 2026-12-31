// ESP32-DMX-Deck-XL — what was happening when free memory dipped
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Parts of the firmware mark what they just did (a live-page update, a house light
// command...). The main loop checks the lowest free memory every pass; when it has
// dropped 4 KB or more since the last note, the device log says how long ago each
// of these happened, so a dip that isn't one web request can still be traced.
#pragma once
#include <Arduino.h>

namespace memwatch {
enum What { WsPush, WsCmd, Mqtt, Kasa, Presets, COUNT };
void mark(What w, uint32_t bytes = 0);
void loop(int livePages);
// Around one job: take low = webui::memLowest() before it and call after(w, low, ms) when
// it's done. If the lowest free memory fell 4 KB or more meanwhile, the log says so.
void after(What w, uint32_t lowBefore, uint32_t startedMs);
}  // namespace memwatch
