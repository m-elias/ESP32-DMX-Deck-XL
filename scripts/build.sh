#!/usr/bin/env bash
# ESP32-DMX-Deck-XL build helper
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Usage: scripts/build.sh <board> [version]
#   board: esp32 | feather-s3 | xiao-s3
# Output: build/dmx-deck-xl-<board>-<version>-ota.bin  (app only: Update / Backup page; keeps settings)
#         build/dmx-deck-xl-<board>-<version>-usb.bin  (complete flash image at 0x0: USB flashing; resets everything)
#           The USB image is the "merged" file: bootloader + partition table + app in one.
# Extra compiler defines can be passed in EXTRA_FLAGS, e.g.
#   EXTRA_FLAGS="-DOTA_TEST_CRASH" scripts/build.sh esp32 v0.2.0-crashtest
set -euo pipefail

BOARD="${1:?board: esp32 | feather-s3 | xiao-s3}"
VERSION="${2:-$(git -C "$(dirname "$0")/.." describe --tags --always --dirty 2>/dev/null || echo dev)}"

case "$BOARD" in
  esp32)      FQBN="esp32:esp32:esp32:PartitionScheme=min_spiffs" ;;  # any ESP32 with 4 MB+ flash (e.g. SparkFun Thing Plus), no deck; two 1.9 MB app slots for OTA
  feather-s3) FQBN="esp32:esp32:adafruit_feather_esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,PartitionScheme=min_spiffs" ;;  # 4 MB: two 1.9 MB app slots for OTA (board default has no OTA). hwcdc: the OTG controller stays free for the deck (USB host)
  xiao-s3)    FQBN="esp32:esp32:XIAO_ESP32S3:USBMode=hwcdc,CDCOnBoot=default,PSRAM=opi,PartitionScheme=default_8MB" ;;  # Seeed XIAO ESP32-S3 (8 MB flash, 8 MB PSRAM): bench testing the deck; doesn't fit the DMX shield
  *) echo "unknown board '$BOARD'" >&2; exit 1 ;;
esac

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SKETCH_DIR="$ROOT/dmx-deck-xl"
NAME=dmx-deck-xl
TMP="$ROOT/build/tmp-$BOARD"
mkdir -p "$ROOT/build" "$TMP"

arduino-cli compile \
  --fqbn "$FQBN" \
  --build-property "compiler.cpp.extra_flags=-DFW_VERSION=\"$VERSION\" ${EXTRA_FLAGS:-}" \
  --output-dir "$TMP" \
  "$SKETCH_DIR"

cp "$TMP/dmx-deck-xl.ino.bin"        "$ROOT/build/$NAME-$BOARD-$VERSION-ota.bin"
cp "$TMP/dmx-deck-xl.ino.merged.bin" "$ROOT/build/$NAME-$BOARD-$VERSION-usb.bin"
echo "Built: build/$NAME-$BOARD-$VERSION-ota.bin (+ -usb.bin)"
