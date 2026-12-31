#!/usr/bin/env bash
# ESP32-DMX-Deck-XL build helper
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Usage: scripts/build.sh <board> [version]
#   board: esp32 | feather-s3 | p4 | p4-old   (P4: p4 for chip v3.01 and newer, p4-old for chips before v3;
#          esptool prints the revision when it connects)
# Output: build/xl-<version>[-<board>]-ota.bin  (app only: Update / Backup page; keeps settings)
#         build/xl-<version>[-<board>]-usb.bin  (complete flash image at 0x0: USB flashing; resets everything)
#           Short, version first, so phones show it: v0.16.0-4 on p4 = xl-0.16.0-4-ota.bin (p4 isn't named).
#           The USB image is the "merged" file: bootloader + partition table + app in one.
# Extra compiler defines can be passed in EXTRA_FLAGS, e.g.
#   EXTRA_FLAGS="-DOTA_TEST_CRASH" scripts/build.sh esp32 v0.2.0-crashtest
set -euo pipefail

BOARD="${1:?board: esp32 | feather-s3 | p4 | p4-old}"
VERSION="${2:-$(git -C "$(dirname "$0")/.." describe --tags --always --dirty 2>/dev/null || echo dev)}"

case "$BOARD" in
  esp32)      FQBN="esp32:esp32:esp32:PartitionScheme=min_spiffs" ;;  # any ESP32 with 4 MB+ flash (e.g. SparkFun Thing Plus), no deck; two 1.9 MB app slots for OTA
  feather-s3) FQBN="esp32:esp32:adafruit_feather_esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,PartitionScheme=min_spiffs" ;;  # 4 MB: two 1.9 MB app slots for OTA (board default has no OTA). hwcdc: the OTG controller stays free for the deck (USB host)
  # Waveshare ESP32-P4-WIFI6-POE-ETH. Laid out for 16 MB of flash (see FLASH below).
  p4-old)     FQBN="esp32:esp32:waveshare_p4_poe_eth:ChipVariant=prev3,USBMode=hwcdc" ;;
  p4)         FQBN="esp32:esp32:waveshare_p4_poe_eth:ChipVariant=postv3,USBMode=hwcdc" ;;
  *) echo "unknown board '$BOARD'" >&2; exit 1 ;;
esac

# The board profile says 32 MB. An image marked 32 MB doesn't start on a 16 MB board, the other way
# round it does, so it's marked 16 MB.
# Layout default_16MB (not in the board's menu): two 6.25 MB app slots and 3.4 MB for uploaded files.
FLASH=(); case "$BOARD" in p4*) FLASH=(--build-property "build.flash_size=16MB" \
  --build-property "build.partitions=default_16MB" --build-property "upload.maximum_size=6553600") ;; esac

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SKETCH_DIR="$ROOT/dmx-deck-xl"
FILE="xl-${VERSION#v}"; [ "$BOARD" = p4 ] || FILE="$FILE-$BOARD"
TMP="$ROOT/build/tmp-$BOARD"
mkdir -p "$ROOT/build" "$TMP"

# The Deck's pages and files, gzipped from the text this build makes (version and
# board included): about a third of the bytes, so a page load holds far less memory.
# dmx-deck-xl/pages_gz.h isn't kept in git; without it the plain pages go out.
case "$BOARD" in feather-s3) TARGET_DEF="-DCONFIG_IDF_TARGET_ESP32S3=1" ;; p4*) TARGET_DEF="-DCONFIG_IDF_TARGET_ESP32P4=1" ;; *) TARGET_DEF="" ;; esac
PAGES="$TMP/pages"; mkdir -p "$PAGES/out"
g++ -std=c++17 -I"$ROOT/tools/preview/stub" -I"$SKETCH_DIR" -DFW_VERSION="\"$VERSION\"" $TARGET_DEF ${EXTRA_FLAGS:-} \
  -o "$PAGES/dump" "$ROOT/tools/preview/dump.cpp"
(cd "$PAGES" && ./dump)
python3 "$SKETCH_DIR/src/webui/tools/gzip_assets.py" --include "src/webui/webui.h" --out "$SKETCH_DIR/pages_gz.h" \
  PRESETS_PAGE="$PAGES/out/presets.html" SETTINGS_PAGE="$PAGES/out/settings.html" \
  DMX_PAGE="$PAGES/out/dmx.html" USERS_PAGE="$PAGES/out/users.html" \
  DECK_CSS="$PAGES/out/deck.css" FADERS_JS="$PAGES/out/faders.js"

# --wrap=esp_wifi_init: lets esp-webui-core cap Wi-Fi's buffers on boards without PSRAM
# (WEBUI_WIFI_BUFS), so a burst of network traffic can't take all the free memory.
arduino-cli compile \
  --fqbn "$FQBN" ${FLASH[@]+"${FLASH[@]}"} \
  --build-property "compiler.c.elf.extra_flags=-Wl,--wrap=esp_wifi_init" \
  --build-property "compiler.cpp.extra_flags=-DWEBUI_WRAP_WIFI_INIT -DFW_VERSION=\"$VERSION\" -DWS_MAX_QUEUED_MESSAGES=8 ${EXTRA_FLAGS:-}" \
  --output-dir "$TMP" \
  "$SKETCH_DIR"

cp "$TMP/dmx-deck-xl.ino.bin"        "$ROOT/build/$FILE-ota.bin"
cp "$TMP/dmx-deck-xl.ino.merged.bin" "$ROOT/build/$FILE-usb.bin"
# P4: without the blank end of the 16 MB image, which took minutes to write. Settings are still reset;
# "Erase all" in the flash tool clears uploaded files too.
case "$BOARD" in p4*) python3 - "$ROOT/build/$FILE-usb.bin" <<'PY'
import sys
d = open(sys.argv[1], "rb").read()
n = (len(d.rstrip(b"\xff")) + 4095) // 4096 * 4096
open(sys.argv[1], "wb").write(d[:n])
PY
;; esac
echo "Built: build/$FILE-ota.bin (+ -usb.bin)"
