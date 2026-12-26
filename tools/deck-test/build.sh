#!/usr/bin/env bash
# Builds the Stream Deck test for the ESP32-P4, one file per chip revision.
# SPDX-License-Identifier: GPL-3.0-or-later
# Usage: tools/deck-test/build.sh [version]
# Output: build/deck-test-<p4|p4-v3>-<version>-usb.bin (complete flash image at 0x0)
#   p4 = chips before v3, p4-v3 = v3.01 and newer; esptool prints the revision when it connects.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"
VERSION="${1:-dev}"
WORK="$ROOT/build/tmp-deck-test/deck-test"; mkdir -p "$WORK"
cp "$HERE/deck-test.ino" "$HERE/testpics.h" "$ROOT/dmx-deck-xl/keys.h" "$ROOT/dmx-deck-xl/keys.cpp" "$WORK/"
for B in p4:prev3 p4-v3:postv3; do
  NAME="${B%%:*}"; OUT="$ROOT/build/tmp-deck-test/$NAME"
  # Marked as 4 MB of flash: starts whatever the board really has.
  arduino-cli compile --fqbn "esp32:esp32:waveshare_p4_poe_eth:ChipVariant=${B##*:},USBMode=hwcdc" \
    --build-property "build.flash_size=4MB" \
    --build-property "compiler.cpp.extra_flags=-DFW_VERSION=\"$VERSION\"" --output-dir "$OUT" "$WORK"
  cp "$OUT/deck-test.ino.merged.bin" "$ROOT/build/deck-test-$NAME-$VERSION-usb.bin"
  echo "Built: build/deck-test-$NAME-$VERSION-usb.bin"
done
