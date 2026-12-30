#!/usr/bin/env bash
# Builds the Stream Deck test for the ESP32-P4, one file per chip revision.
# SPDX-License-Identifier: GPL-3.0-or-later
# Usage: tools/deck-test/build.sh [version]
# Output (complete flash images, for address 0x0):
#   build/xl-deck-test-<version>.bin          chip revision 3.01 and newer
#   build/xl-deck-test-oldchip-<version>.bin  chips before revision 3
# esptool prints the revision when it connects.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"
VERSION="${1:-dev}"
WORK="$ROOT/build/tmp-deck-test/deck-test"; mkdir -p "$WORK"
cp "$HERE/deck-test.ino" "$HERE/testpics.h" "$HERE/keys.h" "$HERE/keys.cpp" "$WORK/"
for B in xl-deck-test:postv3 xl-deck-test-oldchip:prev3; do
  NAME="${B%%:*}"; OUT="$ROOT/build/tmp-deck-test/$NAME"
  # Marked as 4 MB of flash: starts whatever the board really has.
  arduino-cli compile --fqbn "esp32:esp32:waveshare_p4_poe_eth:ChipVariant=${B##*:},USBMode=hwcdc" \
    --build-property "build.flash_size=4MB" \
    --build-property "compiler.cpp.extra_flags=-DFW_VERSION=\"$VERSION\"" --output-dir "$OUT" "$WORK"
  cp "$OUT/deck-test.ino.merged.bin" "$ROOT/build/$NAME-$VERSION.bin"
  echo "Built: build/$NAME-$VERSION.bin"
done
