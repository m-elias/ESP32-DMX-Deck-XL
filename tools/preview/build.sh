#!/bin/sh
# usage: tools/preview/build.sh [sketch dir]   (default: dmx-deck-xl)
set -e
SKETCH=$(cd "${1:-$(dirname "$0")/../../dmx-deck-xl}" && pwd)
cd "$(dirname "$0")"; mkdir -p out shots
g++ -std=c++17 -Istub -I"$SKETCH" -o out/dump dump.cpp && out/dump
echo "Pages written to $(pwd)/out"
