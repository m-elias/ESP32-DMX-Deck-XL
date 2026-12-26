// ESP32-DMX-Deck-XL — board
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The DMX pins are in dmx.cpp (they depend on the chip). Here: what the shared web
// UI (src/webui) needs to know about the board.
#pragma once

#if CONFIG_IDF_TARGET_ESP32S3
#define BOARD_NAME        "Adafruit Feather ESP32-S3"
#else
#define BOARD_NAME        "SparkFun ESP32 Thing Plus"
#endif
#define BUTTON_PIN        0          // BOOT: hold 10 s = clear passwords, 30 s = erase everything; a tap approves a sign-in
#define WEBUI_BUTTON_NAME "BOOT"     // its label on the board
