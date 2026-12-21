// SPDX-License-Identifier: GPL-3.0-or-later
#include "settings.h"
#include <Arduino.h>
#include <Preferences.h>

namespace settings {

static void logf(const char *fmt, ...) {
  char buf[160];
  va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
  Serial.printf("[%7.1fs] settings: %s\r\n", millis() / 1000.0, buf);
}

void begin() {
  Preferences p;
  p.begin("sys", false);
  // Firmware before v0.2.4 saved no version; its format is schema 1.
  int stored = p.getInt("schema", 1);

  if (stored > SCHEMA) {
    // Rolled back to older firmware than the settings were written by.
    // Leave them alone so switching forward again still works.
    logf("saved settings are newer (format %d) than this firmware (format %d); using as-is",
         stored, SCHEMA);
    p.end();
    return;
  }

  // Conversion steps go here, one per version, e.g.:
  //   if (stored == 1) { ...convert 1 -> 2...; stored = 2; }

  if (p.getInt("schema", 0) != SCHEMA) p.putInt("schema", SCHEMA);
  logf("format %d", SCHEMA);
  p.end();
}

void factoryReset() {
  // Every settings namespace. "ota" is left alone: it only records which
  // firmware version is in each slot, for the Firmware page.
  static const char *const NAMESPACES[] = { "net", "auth", "sys", "dmx", "presets", "ui", "deck", "house" };
  for (const char *ns : NAMESPACES) {
    Preferences p;
    if (p.begin(ns, false)) { p.clear(); p.end(); }
  }
  logf("FACTORY RESET: all settings erased, restarting");
  Serial.flush();
  delay(200);
  ESP.restart();
}

}  // namespace settings
