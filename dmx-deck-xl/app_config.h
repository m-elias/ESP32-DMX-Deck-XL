// ESP32-DMX-Deck-XL — names that make this firmware "this project".
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Everything else in the Wi-Fi / firmware-update / sign-in core is generic.
// To reuse it in another project, change these.
#pragma once

#define APP_NAME            "DMX Deck XL"         // page titles and headings
#define APP_BANNER          "ESP32-DMX-Deck-XL"   // serial start-up banner
#define APP_HOSTNAME        "dmx-deck-xl"         // default <name>.local
#define APP_HOTSPOT_PREFIX  "DMX-Deck-XL-"        // + last 4 hex digits of the MAC
#define APP_FW_MARKER       "DMXDECK-FW-VERSION"  // must be in every firmware image
#define APP_COOKIE          "dmxdeck"             // sign-in cookie name
