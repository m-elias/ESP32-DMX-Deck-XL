// ESP32-DMX-Deck-XL — firmware updates over Wi-Fi, with rollback
// SPDX-License-Identifier: GPL-3.0-or-later
//
// How rollback works here:
//  - The ESP32 has two app slots. An upload is written to the slot that is
//    not running, then marked as the one to boot.
//  - On its first boot the new firmware is "pending verify". We tell the
//    Arduino core to leave it that way (verifyRollbackLater() below) and
//    only mark it good once it has run for HEALTHY_AFTER_MS with Wi-Fi
//    handling and the web server up.
//  - If it crashes, hangs (watchdog) or is reset before that, the
//    bootloader marks it bad and boots the previous firmware.

#include "ota.h"
#include "app_config.h"
#include <Update.h>
#include <esp_ota_ops.h>
#include <esp_app_format.h>
#include <esp_chip_info.h>
#include <Preferences.h>

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

// Tell the core not to auto-approve a new image at startup; we do it.
// (C linkage: the core declares the weak default in a C file.)
extern "C" bool verifyRollbackLater() { return true; }

// Version marker embedded in every firmware image of this project. The uploader
// scans incoming files for it, to show which version sits in each slot and
// to refuse .bin files that aren't this project's firmware.
extern "C" const char APP_FW_MARKER_STR[] __attribute__((used)) = APP_FW_MARKER "=" FW_VERSION;

namespace ota {

static constexpr uint32_t HEALTHY_AFTER_MS = 30000;

static bool     s_pendingVerify = false;
static bool     s_restartAt = false;
static uint32_t s_restartAtMs = 0;
static size_t   s_bytes = 0;
static size_t   s_expected = 0;
static String   s_error;

// marker scanner state (pattern stored without the '=' so this code's own
// string doesn't look like a marker)
static const char MARK[] = APP_FW_MARKER;
static size_t   s_markPos = 0;       // chars of MARK matched so far (+1 once '=' matched)
static bool     s_inVersion = false;
static String   s_newVersion;

static void scanForMarker(const uint8_t *d, size_t n) {
  const size_t L = sizeof(MARK) - 1;
  for (size_t i = 0; i < n; i++) {
    char c = (char)d[i];
    if (s_inVersion) {
      if (c == 0 || s_newVersion.length() >= 40) { s_inVersion = false; s_markPos = 0; }
      else s_newVersion += c;
      continue;
    }
    if (!s_newVersion.isEmpty()) return;          // already found one
    if (s_markPos < L) {
      s_markPos = (c == MARK[s_markPos]) ? s_markPos + 1 : (c == MARK[0] ? 1 : 0);
    } else {                                      // matched MARK, need '='
      if (c == '=') { s_inVersion = true; s_newVersion = ""; }
      s_markPos = (c == MARK[0]) ? 1 : 0;
    }
  }
}

static Preferences prefs;
static String slotVersion(const char *label) {
  prefs.begin("ota", true);
  String v = prefs.getString(label, "");
  prefs.end();
  return v;
}
static void setSlotVersion(const char *label, const String &v) {
  prefs.begin("ota", false);
  prefs.putString(label, v);
  prefs.end();
}

static void logf(const char *fmt, ...) {
  char buf[160];
  va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
  Serial.printf("[%7.1fs] ota: %s\r\n", millis() / 1000.0, buf);
}

static const char *stateName(esp_ota_img_states_t s) {
  switch (s) {
    case ESP_OTA_IMG_NEW:            return "new";
    case ESP_OTA_IMG_PENDING_VERIFY: return "pending verify";
    case ESP_OTA_IMG_VALID:          return "valid";
    case ESP_OTA_IMG_INVALID:        return "invalid";
    case ESP_OTA_IMG_ABORTED:        return "aborted";
    default:                         return "undefined";
  }
}

void begin() {
  const esp_partition_t *running = esp_ota_get_running_partition();
  if (slotVersion(running->label) != FW_VERSION) setSlotVersion(running->label, FW_VERSION);
  // Use the marker at runtime so the linker can't drop it from the image.
  logf("version marker: %s", APP_FW_MARKER_STR + sizeof(APP_FW_MARKER "=") - 1);
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(running, &st) == ESP_OK) {
    s_pendingVerify = (st == ESP_OTA_IMG_PENDING_VERIFY);
    logf("running %s from slot %s (%s)", FW_VERSION, running->label, stateName(st));
  } else {
    logf("running %s from slot %s (factory / no OTA state)", FW_VERSION, running->label);
  }
  if (s_pendingVerify) {
    logf("new firmware: will be confirmed after %lus of healthy running", HEALTHY_AFTER_MS / 1000);
  }

  const esp_partition_t *last_invalid = esp_ota_get_last_invalid_partition();
  if (last_invalid) {
    esp_app_desc_t d;
    if (esp_ota_get_partition_description(last_invalid, &d) == ESP_OK) {
      logf("note: firmware in slot %s was not confirmed (crash, hang, or switched away within the check)", last_invalid->label);
    }
  }
}

void loop(bool webServerUp) {
  if (s_pendingVerify && webServerUp && millis() > HEALTHY_AFTER_MS) {
    if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
      logf("firmware %s confirmed good; rollback cancelled", FW_VERSION);
    } else {
      logf("ERROR: could not mark firmware as good");
    }
    s_pendingVerify = false;
  }
  if (s_restartAt && (int32_t)(millis() - s_restartAtMs) >= 0) {
    logf("restarting");
    Serial.flush();
    delay(100);
    ESP.restart();
  }
}

void scheduleRestart(uint32_t delayMs) {
  s_restartAtMs = millis() + delayMs;
  s_restartAt = true;
}

// ---- upload -------------------------------------------------------------

String uploadStart(const String &filename, size_t contentLength) {
  s_bytes = 0;
  s_error = "";
  s_expected = contentLength;
  s_markPos = 0; s_inVersion = false; s_newVersion = "";

  String lower = filename; lower.toLowerCase();
  if (lower.endsWith(".merged.bin") || lower.endsWith("-usb.bin")) {
    return "That's the USB image (-usb.bin). Upload the -ota.bin file instead.";
  }
  if (!lower.endsWith(".bin")) {
    return "Please choose a firmware .bin file.";
  }
  const esp_partition_t *next = esp_ota_get_next_update_partition(nullptr);
  if (!next) return "No update slot available on this board.";
  if (contentLength && contentLength > next->size) {
    return "File is too big for the update slot (" + String(contentLength / 1024) +
           " KB > " + String(next->size / 1024) + " KB).";
  }
  if (Update.isRunning()) Update.abort();
  if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
    return String("Could not start update: ") + Update.errorString();
  }
  logf("receiving %s (%u bytes) into slot %s", filename.c_str(), (unsigned)contentLength, next->label);
  return "";
}

String uploadChunk(uint8_t *data, size_t len, size_t index) {
  if (index == 0) {
    // Sanity-check the image header before writing anything.
    if (len < sizeof(esp_image_header_t) || data[0] != ESP_IMAGE_HEADER_MAGIC) {
      Update.abort();
      return "This isn't ESP32 firmware (bad header).";
    }
    const esp_image_header_t *hdr = (const esp_image_header_t *)data;
    if (hdr->chip_id != CONFIG_IDF_FIRMWARE_CHIP_ID) {
      Update.abort();
      return "This firmware is for a different ESP32 model than this board.";
    }
  }
  scanForMarker(data, len);
  if (Update.write(data, len) != len) {
    String e = String("Write failed: ") + Update.errorString();
    Update.abort();
    return e;
  }
  s_bytes += len;
  return "";
}

String uploadFinish() {
  if (s_newVersion.isEmpty()) {
    Update.abort();
    return "This .bin isn't " APP_NAME " firmware (no version marker found).";
  }
  if (!Update.end(true)) {
    String e = String("Update failed: ") + Update.errorString();
    logf("%s", e.c_str());
    return e;
  }
  const esp_partition_t *next = esp_ota_get_next_update_partition(nullptr);
  if (next) setSlotVersion(next->label, s_newVersion);
  logf("received %s (%u bytes) OK; it will start after the restart",
       s_newVersion.c_str(), (unsigned)s_bytes);
  return "";
}

void uploadAbort() {
  if (Update.isRunning()) Update.abort();
}

size_t uploadedBytes() { return s_bytes; }

// ---- info / manual rollback --------------------------------------------

static String slotJson(const esp_partition_t *p) {
  if (!p) return "null";
  esp_app_desc_t d;
  esp_ota_img_states_t st;
  String j = "{\"label\":\"" + String(p->label) + "\",\"size\":" + String(p->size);
  const bool hasImage = esp_ota_get_partition_description(p, &d) == ESP_OK;
  String v = hasImage ? slotVersion(p->label) : String();
  j += ",\"hasImage\":" + String(hasImage ? "true" : "false");
  if (hasImage) {
    j += ",\"version\":\"" + (v.length() ? v : String("unknown")) + "\"";
    j += ",\"built\":\"" + String(d.date) + " " + String(d.time) + "\"";
  }
  if (esp_ota_get_state_partition(p, &st) == ESP_OK) {
    j += ",\"state\":\"" + String(stateName(st)) + "\"";
  }
  j += "}";
  return j;
}

String infoJson() {
  const esp_partition_t *running = esp_ota_get_running_partition();
  const esp_partition_t *other = esp_ota_get_next_update_partition(nullptr);
  String j = "{";
  j += "\"version\":\"" FW_VERSION "\",";
  j += "\"built\":\"" __DATE__ " " __TIME__ "\",";
  j += "\"chip\":\"" + String(ESP.getChipModel()) + "\",";
  j += "\"pendingVerify\":" + String(s_pendingVerify ? "true" : "false") + ",";
  j += "\"running\":" + slotJson(running) + ",";
  j += "\"other\":" + slotJson(other);
  j += "}";
  return j;
}

String rollBackNow() {
  const esp_partition_t *other = esp_ota_get_next_update_partition(nullptr);
  esp_app_desc_t d;
  esp_ota_img_states_t st;
  if (!other || esp_ota_get_partition_description(other, &d) != ESP_OK) {
    return "There's no previous firmware to go back to.";
  }
  if (esp_ota_get_state_partition(other, &st) == ESP_OK &&
      (st == ESP_OTA_IMG_INVALID || st == ESP_OTA_IMG_ABORTED)) {
    return "The other firmware slot holds a version that was never confirmed. Upload it again to use it.";
  }
  if (esp_ota_set_boot_partition(other) != ESP_OK) {
    return "Could not switch firmware slots.";
  }
  logf("switching back to %s in slot %s", slotVersion(other->label).c_str(), other->label);
  scheduleRestart();
  return "";
}

}  // namespace ota
