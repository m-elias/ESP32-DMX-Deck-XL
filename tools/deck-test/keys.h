// ESP32-DMX-Deck-XL — deck key images
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Draws a Stream Deck key, 96x96 for the XL (12 pt bold) or 72x72 for the MK.2
// (9 pt bold): the preset name centred on up to 3 lines (about 7 characters a
// line), encoded as JPEG, the format both decks take. The Presets page can show these images so names can be
// checked for fit.
#pragma once
#include <Arduino.h>

namespace keys {

constexpr int SIZE_XL = 96, SIZE_MK2 = 72;   // key size, px

enum class Look : uint8_t { Inactive, Active };

// Renders into `out` (capacity `cap`). Returns the JPEG size, 0 on error.
// `micros` (optional) receives the time taken.
size_t render(const char *text, Look look, uint8_t *out, size_t cap, uint32_t *micros = nullptr);

// Any colours (0xRRGGBB). '\n' in the text forces a line break. `flip`
// turns the image upside down and mirrors it (rotate 180°), as both decks
// expect. Empty text draws a plain colour key.
// Coloured keys are drawn as a tile with rounded corners (radius in px, 0 =
// square to the edge), so the colour follows the rounded keycap. Black keys
// are unaffected.
void   setCorner(int radiusPx);
int    corner();

// fill: 0-255 of the key's height filled from the bottom with fillRgb (a hold's progress).
size_t draw(const char *text, uint32_t bg, uint32_t fg, bool flip,
            uint8_t *out, size_t cap, uint32_t *micros = nullptr, uint8_t fill = 0, uint32_t fillRgb = 0,
            int size = SIZE_XL);

}  // namespace keys
