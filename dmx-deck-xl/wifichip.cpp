// ESP32-DMX-Deck-XL — the ESP32-P4 board's Wi-Fi chip (see wifichip.h)
// SPDX-License-Identifier: GPL-3.0-or-later
#include "wifichip.h"
#include "sdkconfig.h"

#if CONFIG_IDF_TARGET_ESP32P4
#include <HTTPClient.h>
#include <Preferences.h>
#include <esp_system.h>
#include <NetworkClientSecure.h>
#include <atomic>
#include <esp32-hal-hosted.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include "kasa_crypto.h"
#include "src/webui/eth.h"
#include "src/webui/webui.h"
#include "src/webui/restarts.h"

namespace wifichip {

// Espressif's ESP-Hosted for the C6, matching Arduino core 4.0.0. With another core: change
// all four (hostedGetUpdateURL() names the file). A mismatch only switches the button off.
constexpr uint32_t WANT[3] = { 2, 13, 1 };
constexpr size_t   SIZE = 1244160;
static const char  URL[] = "https://espressif.github.io/arduino-esp32/hosted/esp32c6-v2.13.1.bin";
static const uint8_t SHA[32] = {
  0x2d, 0x8a, 0x98, 0x80, 0x16, 0x80, 0xf1, 0xfe, 0xcc, 0xdc, 0x8c, 0x20, 0xac, 0xe0, 0x56, 0x17,
  0xc4, 0x25, 0xd4, 0xf8, 0xf5, 0x04, 0x1f, 0xd5, 0xb1, 0x7c, 0xb8, 0xdc, 0x80, 0x2c, 0x64, 0x3f };
constexpr size_t CHUNK = 1400;

enum State : uint8_t { Idle, Checking, Downloading, Writing, Restarting };
static std::atomic<uint8_t> s_state{Idle};
static std::atomic<int>  s_pct{0};
static std::atomic<bool> s_checked{false}, s_link{false}, s_failedWrite{false};
static std::atomic<uint32_t> s_have{0};                 // major << 16 | minor << 8 | patch; 0 = didn't say
static std::atomic<const char *> s_err{""};

static void logf(const char *fmt, ...) {
  char b[160]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof(b), fmt, ap); va_end(ap);
  Serial.printf("[%7.1fs] wifi chip: %s\r\n", millis() / 1000.0, b);
}
static uint32_t pack(uint32_t a, uint32_t b, uint32_t c) { return a << 16 | b << 8 | c; }
static String name(uint32_t v) { return v ? String(v >> 16) + "." + String(v >> 8 & 255) + "." + String(v & 255) : String(); }
static bool coreMatches() { uint32_t a, b, c; hostedGetHostVersion(&a, &b, &c); return a == WANT[0] && b == WANT[1] && c == WANT[2]; }

// Starts the link to the chip (it stays up) and reads its version.
// ESP-Hosted can restart the device when the chip is dead. The Update page asks by itself, and
// it's also where a fix gets installed, so after such a restart it isn't asked again until the
// power has been off: a mark in the settings says a try never came back.
static bool readVersion() {
  if (!hostedIsInitialized()) {
    Preferences p; p.begin("wifichip", false);
    if (p.getBool("ask", false) && esp_reset_reason() != ESP_RST_POWERON) {
      p.end(); logf("not asked: the device restarted the last time");
      s_link = false; s_checked = true; return false;
    }
    p.putBool("ask", true);
    const bool up = hostedInitWiFi();
    p.remove("ask"); p.end();
    if (!up) { s_link = false; s_checked = true; return false; }
  }
  uint32_t a = 0, b = 0, c = 0;
  hostedGetSlaveVersion(&a, &b, &c);
  s_have = pack(a, b, c); s_link = true; s_checked = true;
  return true;
}

static const char *download(uint8_t *buf) {
  NetworkClientSecure tls;
  tls.setInsecure();                                    // the SHA-256 below is what proves the file is genuine
  HTTPClient http;
  http.setTimeout(10000);
  if (!http.begin(tls, URL)) return "The download couldn't start.";
  const int code = http.GET();
  if (code != 200) { logf("download: HTTP %d", code); http.end(); return "The download didn't start. Check that this network has internet access."; }
  if (http.getSize() != (int)SIZE) { logf("download: %d bytes offered", http.getSize()); http.end(); return "The file on the server isn't the expected one."; }
  NetworkClient *in = http.getStreamPtr();
  size_t got = 0; uint32_t last = millis();
  while (got < SIZE) {
    const int n = in->available() ? in->read(buf + got, min<size_t>(SIZE - got, 4096)) : 0;
    if (n > 0) { got += n; last = millis(); s_pct = got * 100 / SIZE; continue; }
    if (millis() - last > 15000 || (!in->connected() && !in->available())) break;
    delay(5);
  }
  http.end();
  if (got != SIZE) { logf("download: stopped at %u of %u bytes", (unsigned)got, (unsigned)SIZE); return "The download was cut off. Try again."; }
  uint8_t h[32];
  kcrypto::sha256(buf, SIZE, h);
  if (memcmp(h, SHA, 32)) { logf("download: wrong SHA-256"); return "The downloaded file is damaged or not the expected one."; }
  return nullptr;
}

static const char *write(const uint8_t *img) {
  uint8_t *chunk = (uint8_t *)heap_caps_malloc(CHUNK, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!chunk) return "Not enough memory.";
  bool ok = hostedBeginUpdate();
  if (!ok) { heap_caps_free(chunk); return "The Wi-Fi chip refused the update. Nothing was written."; }
  for (size_t off = 0; ok && off < SIZE; off += CHUNK) {
    const size_t n = min(SIZE - off, CHUNK);
    memcpy(chunk, img + off, n);
    ok = hostedWriteUpdate(chunk, n);
    s_pct = (off + n) * 100 / SIZE;
  }
  heap_caps_free(chunk);
  // Stopped half-way: no hostedEndUpdate(). Older chip firmware switches to the new image there,
  // whatever state it's in; without it the chip keeps running the old one.
  if (!ok) { s_failedWrite = true; return "Writing to the Wi-Fi chip stopped. It should still have its old firmware. Restart the device before trying again."; }
  if (!hostedEndUpdate()) { s_failedWrite = true; return "The Wi-Fi chip didn't accept the new firmware. Restart the device before trying again."; }
  // From 2.6 the chip waits for this before it switches. Older ones already have, and asking
  // them would wait for an answer until the chip restarts under us.
  if (s_have >= pack(2, 6, 0) && !hostedActivateUpdate()) {
    s_failedWrite = true; return "The Wi-Fi chip didn't switch to the new firmware. Restart the device before trying again."; }
  return nullptr;
}

static void checkTask(void *) {
  const bool ok = readVersion();
  if (!ok) logf("no link to the chip");
  else logf("firmware %s, this firmware expects %lu.%lu.%lu", s_have ? name(s_have).c_str() : "unknown (it didn't say)",
            (unsigned long)WANT[0], (unsigned long)WANT[1], (unsigned long)WANT[2]);
  s_state = Idle;
  vTaskDelete(nullptr);
}

static void updateTask(void *) {
  const char *e = nullptr;
  uint8_t *img = (uint8_t *)heap_caps_malloc(SIZE, MALLOC_CAP_SPIRAM);
  if (!img) e = "Not enough memory.";
  if (!e) { logf("downloading %s", URL); e = download(img); }
  if (!e) {
    logf("downloaded and checked; writing. Keep the power on");
    s_pct = 0; s_state = Writing;
    if (!readVersion()) e = "No link to the Wi-Fi chip. Nothing was written.";
  }
  if (!e) { const uint32_t t0 = millis(); e = write(img); if (!e) logf("written in %lu ms", (unsigned long)(millis() - t0)); }
  if (img) heap_caps_free(img);
  if (e) { logf("update failed: %s", e); s_err = e; s_state = Idle; }
  else { logf("restarting"); s_state = Restarting; 
    // Straight away: the chip restarts by itself a moment later, and ESP-Hosted crashes the
    // device when the link drops under it.
    restarts::because("Wi-Fi chip"); delay(200); Serial.flush(); webui::appBeforeRestart(); ESP.restart(); }
  vTaskDelete(nullptr);
}

String check() {
  uint8_t idle = Idle;
  if (!s_state.compare_exchange_strong(idle, Checking)) return "";
  if (xTaskCreate(checkTask, "c6check", 6144, nullptr, 1, nullptr) != pdPASS) { s_state = Idle; return "Not enough memory."; }
  return "";
}

String update() {
  if (!coreMatches()) return "This firmware doesn't know the right version for the Wi-Fi chip.";
  if (!eth::hasIp()) return "Plug in the network cable first: Wi-Fi can't be used while its chip is updated.";
  if (s_failedWrite) return "Restart the device before trying again.";
  // A new install restarted before its 30 s confirmation is rolled back.
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY)
    return "The device's own update is still being confirmed. Try again in half a minute.";
  uint8_t idle = Idle;
  if (!s_state.compare_exchange_strong(idle, Downloading)) return "The Wi-Fi chip is busy. Try again in a moment.";
  s_err = ""; s_pct = 0;
  if (xTaskCreate(updateTask, "c6update", 12288, nullptr, 1, nullptr) != pdPASS) { s_state = Idle; return "Not enough memory."; }
  return "";
}

bool updating() { return s_state >= Downloading; }
bool writing()  { return s_state >= Writing; }

String json() {
  static const char *const N[] = { "idle", "checking", "downloading", "writing", "restarting" };
  const String want = name(pack(WANT[0], WANT[1], WANT[2]));
  return String("{\"state\":\"") + N[s_state] + "\",\"pct\":" + String((int)s_pct) + ",\"checked\":" + (s_checked ? "true" : "false") +
         ",\"link\":" + (s_link ? "true" : "false") + ",\"have\":\"" + name(s_have) + "\",\"want\":\"" + want +
         "\",\"known\":" + (coreMatches() ? "true" : "false") + ",\"cable\":" + (eth::hasIp() ? "true" : "false") +
         ",\"err\":\"" + String(s_err.load()) + "\"}";
}

}  // namespace wifichip
#else
namespace wifichip {
String json()   { return "{}"; }
String check()  { return "This board has no separate Wi-Fi chip."; }
String update() { return check(); }
bool updating() { return false; }
bool writing()  { return false; }
}
#endif
