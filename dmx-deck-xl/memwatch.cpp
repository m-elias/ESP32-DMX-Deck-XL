// ESP32-DMX-Deck-XL — what was happening when free memory dipped (see memwatch.h)
// SPDX-License-Identifier: GPL-3.0-or-later
#include "memwatch.h"
#include "src/webui/webui.h"
#include "src/webui/devlog.h"
#include <esp_heap_caps.h>

namespace memwatch {

static const char *const NAME[COUNT] = {"live update", "live-page command", "house MQTT", "Kasa switch", "presets list"};
static volatile uint32_t s_at[COUNT];      // millis() of the last one (0 = never)
static volatile uint32_t s_bytes[COUNT];

void mark(What w, uint32_t bytes) { s_at[w] = millis(); s_bytes[w] = bytes; }

// The device log keeps lines of up to 95 characters: a long note is split between
// list items ("a, b, c") so nothing is cut off on the Update page.
static void addLong(const String &text) {
  constexpr int MAX = 90;
  String rest = text;
  while (rest.length() > MAX) {
    int cut = rest.lastIndexOf(", ", MAX);
    if (cut < 20) cut = MAX; else cut += 1;          // keep the comma on this line
    devlog::add("memory", rest.substring(0, cut).c_str());
    rest = "  " + rest.substring(cut);
    rest.replace("   ", "  ");
  }
  devlog::add("memory", rest.c_str());
}

// What the web server was answering: a page load is several requests at once, each
// holding send buffers, so this is often the bigger part of a dip.
static void requestsLine() {
  const String req = webui::requestsNow();
  addLong("web requests then: " + (req.length() ? req : String("none")));
}

void after(What w, uint32_t lowBefore, uint32_t startedMs) {
  const uint32_t low = webui::memLowest();
  if (low + 4096 > lowBefore) return;
  char buf[120];
  snprintf(buf, sizeof(buf), "lowest fell from %lu to %lu KB during a %s (%lu ms)", (unsigned long)(lowBefore / 1024),
           (unsigned long)(low / 1024), NAME[w], (unsigned long)(millis() - startedMs));
  devlog::add("memory", buf);
  requestsLine();
}

void loop(int livePages) {
  static uint32_t noted = 0;
  const uint32_t low = webui::memLowest();
  if (!noted) { noted = low; return; }
  if (low + 4096 > noted) return;
  noted = low;
  const uint32_t now = millis();
  char buf[120];
  snprintf(buf, sizeof(buf), "lowest now %lu KB (free %lu KB, biggest block %lu KB), %d live page(s)",
           (unsigned long)(low / 1024), (unsigned long)(webui::memFree() / 1024),
           (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) / 1024), livePages);
  devlog::add("memory", buf);
  String last;
  for (int i = 0; i < COUNT; i++) {
    if (!s_at[i]) continue;
    if (last.length()) last += ", ";
    last += NAME[i];
    if (s_bytes[i]) last += " (" + String(s_bytes[i]) + " B)";
    last += " " + String(now - s_at[i]) + " ms ago";
  }
  if (last.length()) addLong("last: " + last);
  requestsLine();
}

}  // namespace memwatch
