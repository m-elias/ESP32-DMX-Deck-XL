// ESP32-DMX-Deck-XL — firmware updates over Wi-Fi, with rollback
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Arduino.h>

namespace ota {

// Call early in setup(). Reports whether this boot is a freshly installed
// update that still has to prove itself.
void begin();

// Call from loop(). Once the app has run healthily for HEALTHY_AFTER_MS with
// the web server up, a pending update is marked good (cancelling rollback).
// If the app crashes or resets before then, the bootloader boots the
// previous firmware instead.
void loop(bool webServerUp);

// Upload pipeline, driven by the web server's upload callback.
// Returns an empty string on success, otherwise a human-readable error.
String uploadStart(const String &filename, size_t contentLength);
String uploadChunk(uint8_t *data, size_t len, size_t index);
String uploadFinish();
void   uploadAbort();
size_t uploadedBytes();

// Ask for a restart a moment from now (after the HTTP reply has gone out).
void scheduleRestart(uint32_t delayMs = 1500);

// Info for the Firmware page (JSON object).
String infoJson();

// Switch to the other firmware slot, if it holds a valid image. Returns an
// empty string on success (restart scheduled) or an error message.
String rollBackNow();

}  // namespace ota
