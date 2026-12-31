// ESP32-DMX-Deck-XL — the operator account
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Arduino.h>

namespace users {
void   begin();
bool   operatorPasswordSet();
String operatorHash();                          // for backups ("salt$hash")
String setOperatorPassword(const String &pw);   // "" removes it; returns "" or an error
String importOperatorHash(const String &h);     // restore from a backup
}  // namespace users
