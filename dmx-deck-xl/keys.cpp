// ESP32-DMX-Deck-XL — deck key images
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Fonts: GNU FreeFont (FreeSansBold) as converted by Adafruit GFX, GPLv3 with
// the font exception.
#include "keys.h"
#include <Adafruit_GFX.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSans12pt7b.h>
#include <JPEGENC.h>
#if CONFIG_IDF_TARGET_ESP32S3
#include <esp_jpeg_enc.h>          // Espressif's encoder, part of the ESP32 core
#define HAVE_ESP_JPEG 1
#endif
#include <mutex>
#include <algorithm>

namespace keys {

static volatile int s_corner = 10;
void setCorner(int r) { s_corner = constrain(r, 0, 24); }
int  corner() { return s_corner; }
static volatile int s_encoder = 0;
void setEncoder(int e) { s_encoder = constrain(e, 0, 2); }

static constexpr int MARGIN = 4;                 // keep text off the rounded key edge
static constexpr int MAXW = SIZE - 2 * MARGIN;

struct FontStep { const GFXfont *font; int ascent, lineH, maxLines; };
static const FontStep STEPS[] = {
  // One size on every key (12 pt: three lines fit, as "Master / - / 100%" needs).
  { &FreeSansBold12pt7b, 17, 23, 3 },
  { &FreeSans12pt7b,     17, 23, 3 },   // not bold: a little narrower, for words like "Console"
};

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

// Greedy word wrap. Returns false if a word is too wide or there are too many lines.
static bool wrapWords(const String &text, int maxLines, String *lines, int &n) {
  n = 0;
  String cur;
  int from = 0;
  while (from <= (int)text.length()) {
    int sp = text.indexOf(' ', from);
    String word = text.substring(from, sp < 0 ? text.length() : sp);
    from = sp < 0 ? text.length() + 1 : sp + 1;
    if (word.isEmpty()) continue;
    if (textWidth(word) > MAXW) return false;
    String trial = cur.length() ? cur + " " + word : word;
    if (textWidth(trial) <= MAXW) { cur = trial; continue; }
    if (n == maxLines) return false;
    lines[n++] = cur; cur = word;
  }
  if (cur.length()) { if (n == maxLines) return false; lines[n++] = cur; }
  return true;
}

// Last resort: break anywhere (very long single words).
static void wrapChars(const String &text, int maxLines, String *lines, int &n) {
  n = 0;
  String cur;
  for (size_t i = 0; i < text.length() && n < maxLines; i++) {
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

#if HAVE_ESP_JPEG
// Standard baseline JPEG, no restart markers. Encoder and input buffer are kept.
static size_t encodeEsp(bool s444, uint8_t *out, size_t cap) {
  static jpeg_enc_handle_t enc = nullptr;
  static bool enc444 = false;
  static uint8_t *in = nullptr;                   // the encoder needs 16-byte alignment
  constexpr int BYTES = SIZE * SIZE * 2;
  if (!in) in = (uint8_t *)jpeg_calloc_align(BYTES, 16);
  if (!in) return 0;
  if (enc && enc444 != s444) { jpeg_enc_close(enc); enc = nullptr; }
  if (!enc) {
    jpeg_enc_config_t c = {};
    c.width = SIZE; c.height = SIZE;
    c.src_type = JPEG_PIXEL_FORMAT_RGB565_LE;
    c.subsampling = s444 ? JPEG_SUBSAMPLE_444 : JPEG_SUBSAMPLE_420;
    c.quality = 90;
    c.rotate = JPEG_ROTATE_0D;
    if (jpeg_enc_open(&c, &enc) != JPEG_ERR_OK) { enc = nullptr; return 0; }
    enc444 = s444;
  }
  memcpy(in, s_canvas->getBuffer(), BYTES);
  int len = 0;
  return jpeg_enc_process(enc, in, BYTES, out, (int)cap, &len) == JPEG_ERR_OK && len > 0 ? (size_t)len : 0;
}
#endif

size_t render(const char *text, Look look, uint8_t *out, size_t cap, uint32_t *micros) {
  // Colours (global key colours become settings in Stage 5)
  return draw(text, look == Look::Active ? 0x2ECC71 : 0x000000, look == Look::Active ? 0x000000 : 0xFFFFFF,
              false, out, cap, micros);
}

size_t draw(const char *text, uint32_t bgRgb, uint32_t fgRgb, bool flip, uint8_t *out, size_t cap, uint32_t *micros,
            uint8_t fill, uint32_t fillRgb) {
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
  s_canvas->setTextColor(fg);
  s_canvas->setTextWrap(false);

  String t(text); t.trim();
  const bool explicitLines = t.indexOf('\n') >= 0;
  String lines[3];
  int n = 0;
  const FontStep *step = nullptr;
  for (const FontStep &fs : STEPS) {
    s_canvas->setFont(fs.font);
    if (explicitLines ? splitLines(t, fs.maxLines, lines, n) : wrapWords(t, fs.maxLines, lines, n)) { step = &fs; break; }
  }
  if (!step) {                                    // nothing fits by words
    step = &STEPS[0];
    s_canvas->setFont(step->font);
    wrapChars(t, step->maxLines, lines, n);
  }

  int y = (SIZE - n * step->lineH) / 2 + step->ascent;
  for (int i = 0; i < n; i++, y += step->lineH) {
    int16_t x1, y1; uint16_t w, h;
    s_canvas->getTextBounds(lines[i].c_str(), 0, 0, &x1, &y1, &w, &h);
    s_canvas->setCursor((SIZE - (int)w) / 2 - x1, y);
    s_canvas->print(lines[i]);
  }

  if (flip) {                                     // rotate 180°: reverse the pixel order
    uint16_t *px = s_canvas->getBuffer();
    std::reverse(px, px + SIZE * SIZE);
  }

#if HAVE_ESP_JPEG
  if (s_encoder != 2) {
    const size_t n = encodeEsp(s_encoder == 1, out, cap);
    if (micros) *micros = (uint32_t)esp_timer_get_time() - t0;
    return n;
  }
#endif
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
