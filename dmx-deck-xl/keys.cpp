// ESP32-DMX-Deck-XL — deck key images
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Fonts: GNU FreeFont (FreeSans) as converted by Adafruit GFX, GPLv3 with
// the font exception.
#include "keys.h"
#include <Adafruit_GFX.h>
#include <Fonts/FreeSans12pt7b.h>
#include <Fonts/FreeSans24pt7b.h>
#include <JPEGENC.h>
#include <mutex>
#include <algorithm>

namespace keys {

static volatile int s_corner = 10;
void setCorner(int r) { s_corner = constrain(r, 0, 24); }
int  corner() { return s_corner; }

static constexpr int MARGIN = 4;                 // keep text off the rounded key edge
static constexpr int MAXW = SIZE - 2 * MARGIN;

// One font and size on every key: 12 pt, so three lines fit ("Master / - / 100%"). Not bold:
// sharper on the XL, and narrower.
static const GFXfont *const FONT = &FreeSans12pt7b;
static constexpr int ASCENT = 17, LINE_H = 23, MAX_LINES = 3;

static std::mutex   mtx;
static GFXcanvas16 *s_canvas = nullptr;
static JPEGENC      s_jpeg;

static uint16_t rgb565(uint32_t rgb) {
  return ((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F);
}

static int textWidth(const String &s) {
  int16_t x1, y1; uint16_t w, h;
  s_canvas->getTextBounds(s.c_str(), 0, 0, &x1, &y1, &w, &h);
  return w;
}

// Greedy word wrap at spaces, and after hyphens and + ("dmx-deck" can break as
// "dmx-" / "deck"). Returns false if a word is too wide or there are too many lines.
static bool wrapWords(const String &text, int maxLines, String *lines, int &n) {
  n = 0;
  String cur;
  bool curEndsHyphen = false;                     // join the next piece without a space
  size_t from = 0;
  while (from < text.length()) {
    size_t end = from;                            // the piece runs to a space or past a hyphen
    while (end < text.length() && text[end] != ' ' && !((text[end] == '-' || text[end] == '+') && end > from)) end++;
    const bool hyphen = end < text.length() && text[end] != ' ';
    String word = text.substring(from, hyphen ? end + 1 : end);
    from = hyphen ? end + 1 : end + 1;
    if (word.isEmpty() || word == " ") continue;
    if (textWidth(word) > MAXW) return false;
    String trial = cur.length() ? cur + (curEndsHyphen ? "" : " ") + word : word;
    if (textWidth(trial) <= MAXW) { cur = trial; curEndsHyphen = hyphen; continue; }
    if (n == maxLines) return false;
    lines[n++] = cur; cur = word; curEndsHyphen = hyphen;
  }
  if (cur.length()) { if (n == maxLines) return false; lines[n++] = cur; }
  return true;
}

// Last resort: break anywhere (very long single words); '\n' still starts a line.
static void wrapChars(const String &text, int maxLines, String *lines, int &n) {
  n = 0;
  String cur;
  for (size_t i = 0; i < text.length() && n < maxLines; i++) {
    if (text[i] == '\n') { if (cur.length()) lines[n++] = cur; cur = ""; continue; }
    String trial = cur + text[i];
    if (textWidth(trial) > MAXW && cur.length()) { lines[n++] = cur; cur = String(text[i]); }
    else cur = trial;
  }
  if (cur.length() && n < maxLines) lines[n++] = cur;
}

// Explicit lines ('\n'): fit if there are few enough and each is narrow enough.
static bool splitLines(const String &text, int maxLines, String *lines, int &n) {
  n = 0;
  int from = 0;
  while (true) {
    int nl = text.indexOf('\n', from);
    String l = text.substring(from, nl < 0 ? text.length() : nl); l.trim();
    if (n == maxLines) return false;
    if (textWidth(l) > MAXW) {                    // too wide: break this line at its spaces
      int k = 0;
      if (!wrapWords(l, maxLines - n, lines + n, k)) return false;
      n += k;
    } else lines[n++] = l;
    if (nl < 0) return true;
    from = nl + 1;
  }
}

size_t render(const char *text, Look look, uint8_t *out, size_t cap, uint32_t *micros) {
  // Colours (global key colours become settings in Stage 5)
  return draw(text, look == Look::Active ? 0x2ECC71 : 0x000000, look == Look::Active ? 0x000000 : 0xFFFFFF,
              false, out, cap, micros);
}

size_t draw(const char *text, uint32_t bgRgb, uint32_t fgRgb, bool flip, uint8_t *out, size_t cap, uint32_t *micros,
            uint8_t fill, uint32_t fillRgb, bool pin) {
  std::lock_guard<std::mutex> lk(mtx);
  const uint32_t t0 = micros ? (uint32_t)esp_timer_get_time() : 0;
  if (!s_canvas) s_canvas = new GFXcanvas16(SIZE, SIZE);
  if (!s_canvas || !s_canvas->getBuffer()) return 0;

  const uint16_t bg = rgb565(bgRgb);
  const uint16_t fg = rgb565(fgRgb);
  if (s_corner > 0 && bgRgb != 0x000000) {        // rounded tile, 3 px in from the edge
    s_canvas->fillScreen(0x0000);
    // The setting (0-20) was chosen on 72 px keys: scale it by 4/3 so it looks the same.
    s_canvas->fillRoundRect(3, 3, SIZE - 6, SIZE - 6, (s_corner * 4 + 1) / 3, bg);
  } else s_canvas->fillScreen(bg);
  if (fill) {                                     // the lower part in fillRgb, inside the key's shape
    const uint16_t fc = rgb565(fillRgb), black = 0x0000;
    const int top = SIZE - (SIZE * fill + 127) / 255;
    uint16_t *px = s_canvas->getBuffer();
    const bool tile = s_corner > 0 && bgRgb != 0x000000;
    for (int y = top; y < SIZE; y++)
      for (int x = 0; x < SIZE; x++) {
        uint16_t &p = px[y * SIZE + x];
        if (!tile || p != black) p = fc;          // keep a rounded tile's corners dark
      }
  }
  const uint16_t frame = rgb565(0x4DB2FF);
  if (pin) {                                      // behind the text, which can reach the edge
    const int r = s_corner > 0 ? (s_corner * 4 + 1) / 3 : 0;
    s_canvas->fillRoundRect(3, 3, SIZE - 6, SIZE - 6, r, frame);
    s_canvas->fillRoundRect(7, 7, SIZE - 14, SIZE - 14, max(0, r - 4), bg);
  }
  s_canvas->setTextColor(fg);
  s_canvas->setTextWrap(false);

  if (text[0] == BIG) {                           // the deck's keyboard: one big character, and a small one top right
    const char c[2] = { text[1], 0 }, alt[2] = { text[1] ? text[2] : '\0', 0 };
    int16_t x1, y1; uint16_t w, h;
    s_canvas->setFont(&FreeSans24pt7b);
    s_canvas->getTextBounds(c, 0, 0, &x1, &y1, &w, &h);
    s_canvas->setCursor((SIZE - (int)w) / 2 - x1 - (alt[0] ? 8 : 0), 65);    // on one line, so . and , sit low
    s_canvas->print(c);
    if (alt[0]) {
      s_canvas->setFont(FONT);
      s_canvas->getTextBounds(alt, 0, 0, &x1, &y1, &w, &h);
      s_canvas->setTextColor(rgb565(0x7FC4FF));
      s_canvas->setCursor(SIZE - 12 - (int)w - x1, 12 + ASCENT);
      s_canvas->print(alt);
    }
    text = "";
  }
  String t(text); t.trim();
  const bool explicitLines = t.indexOf('\n') >= 0;
  String lines[MAX_LINES];
  int n = 0;
  s_canvas->setFont(FONT);
  if (!(explicitLines ? splitLines(t, MAX_LINES, lines, n) : wrapWords(t, MAX_LINES, lines, n)))
    wrapChars(t, MAX_LINES, lines, n);            // doesn't fit by words

  int y = (SIZE - n * LINE_H) / 2 + ASCENT;
  for (int i = 0; i < n; i++, y += LINE_H) {
    int16_t x1, y1; uint16_t w, h;
    s_canvas->getTextBounds(lines[i].c_str(), 0, 0, &x1, &y1, &w, &h);
    s_canvas->setCursor((SIZE - (int)w) / 2 - x1, y);
    s_canvas->print(lines[i]);
  }

  if (pin) {                                      // in the corner, clear of three lines of text
    s_canvas->fillCircle(86, 10, 7, rgb565(0x0B1420));
    s_canvas->fillRect(84, 4, 5, 6, frame); s_canvas->fillRect(82, 10, 9, 2, frame); s_canvas->fillRect(86, 12, 1, 4, frame);
  }

  if (flip) {                                     // rotate 180°: reverse the pixel order
    uint16_t *px = s_canvas->getBuffer();
    std::reverse(px, px + SIZE * SIZE);
  }

  JPEGENCODE enc;
  if (s_jpeg.open(out, (int)cap) != JPEGE_SUCCESS) return 0;
  if (s_jpeg.encodeBegin(&enc, SIZE, SIZE, JPEGE_PIXEL_RGB565, JPEGE_SUBSAMPLE_444, JPEGE_Q_HIGH) != JPEGE_SUCCESS) {
    s_jpeg.close(); return 0;
  }
  s_jpeg.addFrame(&enc, (uint8_t *)s_canvas->getBuffer(), SIZE * 2);
  const int len = s_jpeg.close();
  if (micros) *micros = (uint32_t)esp_timer_get_time() - t0;
  return len > 0 ? (size_t)len : 0;
}

}  // namespace keys
