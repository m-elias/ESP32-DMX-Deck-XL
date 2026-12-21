// ESP32-DMX-Deck-XL — deck key images
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Draws a square Stream Deck key (72 px on the MK.2, 96 px on the XL): the
// preset name centred in bold, up to 3 lines, and encodes it as JPEG, the
// format both decks take. On the XL the text is 4/3 larger (12 pt instead of
// 9 pt), so the same number of characters fits on a key as on the MK.2.
// The Presets page can show these images so names can be checked for fit.
#pragma once
#include <Arduino.h>

namespace keys {

constexpr int SIZE = 72;      // MK.2 (the default)
constexpr int SIZE_XL = 96;   // Stream Deck XL

// Key size in px for the images drawn from now on: SIZE or SIZE_XL (other
// values are ignored). Call it when a deck is connected, before drawing.
void setSize(int px);
int  size();

enum class Look : uint8_t { Inactive, Active };

// Renders into `out` (capacity `cap`). Returns the JPEG size, 0 on error.
// `micros` (optional) receives the time taken.
size_t render(const char *text, Look look, uint8_t *out, size_t cap, uint32_t *micros = nullptr);

// Any colours (0xRRGGBB). '\n' in the text forces a line break. `flip`
// turns the image upside down and mirrors it (rotate 180°), as the MK.2
// expects. Empty text draws a plain colour key.
// Coloured keys are drawn as a tile with rounded corners (radius in px, 0 =
// square to the edge), so the colour follows the rounded keycap. Black keys
// are unaffected.
void   setCorner(int radiusPx);
int    corner();

// fill: 0-255 of the key's height filled from the bottom with fillRgb (a hold's progress).
size_t draw(const char *text, uint32_t bg, uint32_t fg, bool flip,
            uint8_t *out, size_t cap, uint32_t *micros = nullptr, uint8_t fill = 0, uint32_t fillRgb = 0);

}  // namespace keys
