// ESP32-DMX-Deck-XL — board
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The DMX pins are in dmx.cpp (they depend on the chip). Here: what the shared web
// UI (src/webui) needs to know about the board.
#pragma once

#if CONFIG_IDF_TARGET_ESP32S3
#define BOARD_NAME        "Adafruit Feather ESP32-S3"
#define DECK_PORT_TEXT    "The deck plugs into this board's USB-C port, powered from the shield's 5 V terminal."
#elif CONFIG_IDF_TARGET_ESP32P4
#define BOARD_NAME        "Waveshare ESP32-P4-WIFI6-POE-ETH"
#define DECK_PORT_TEXT    "The deck plugs into this board's USB-A socket."
// Wired Ethernet: IP101 on RMII, clocked by the PHY (the pins are the P4's defaults).
#include <ETH.h>
#define ETH_PHY_TYPE_     ETH_PHY_IP101
#define ETH_PHY_ADDR_     1
#define ETH_PHY_MDC_      31
#define ETH_PHY_MDIO_     52
#define ETH_PHY_POWER_    51
#define ETH_CLK_MODE_     EMAC_CLK_EXT_IN
// The board's BOOT button is on GPIO35, which Ethernet uses. An optional push button
// from GPIO23 to GND does the same job; nothing connected = never pressed.
#define BUTTON_PIN        23
#define WEBUI_BUTTON_NAME "recovery (GPIO23, if fitted)"
#else
#define BOARD_NAME        "SparkFun ESP32 Thing Plus"
#define DECK_PORT_TEXT    ""
#endif
#ifndef BUTTON_PIN
#define BUTTON_PIN        0          // BOOT: hold 10 s = clear passwords, 30 s = erase everything; a tap approves a sign-in
#define WEBUI_BUTTON_NAME "BOOT"     // its label on the board
#endif
