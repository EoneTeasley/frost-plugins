#!/bin/bash
# Builds the pedal program and brings Frost Cab's own pictures into the page (they follow FrostCab/art/out).
set -e
cd "$(dirname "$0")/.."
mkdir -p build web/art
clang++ -std=c++20 -O2 -Wall -Wextra -o build/frostpedal src/main.cpp \
  $( [ -f third_party/miniaudio.h ] && [ "$(uname)" = Darwin ] && echo "-framework CoreAudio -framework AudioToolbox -framework CoreFoundation" ) \
  $( [ "$(uname)" = Linux ] && echo "-lpthread -ldl -lm" )
ART=../FrostCab/art/out
cp "$ART"/pedal-*.png "$ART"/head-*.png "$ART"/cab-[0-9]*.png "$ART"/layout.json web/art/
cp ../FrostCab/au/Resources/wall-*.jpg web/art/
echo "built build/frostpedal; $(ls web/art | wc -l | tr -d ' ') pictures in web/art"
