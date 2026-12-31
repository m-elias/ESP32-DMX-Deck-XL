// SPDX-License-Identifier: GPL-3.0-or-later
// Settings format version, so an OTA update can convert saved settings
// instead of losing them when the storage format changes.
#pragma once

namespace settings {

// Bump this whenever the way settings are stored changes, and add a
// conversion step in settings.cpp for the old version.
constexpr int SCHEMA = 1;

// Call first in setup(), before anything reads its settings.
void begin();

}  // namespace settings
