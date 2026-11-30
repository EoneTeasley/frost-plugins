#!/bin/bash
# Build Frost Cab (not installed), then open the BUILT plugin the way FL does and check it (tools/cab_check.mm).
# cab_check compares the plugin to the offline rig SAMPLE FOR SAMPLE, so it is built with the plugin's own -O3:
# the shared oversampler's float dot products round differently under another optimisation level (9e-6 at -O2).
set -e
cd "$(dirname "$0")"
NOINSTALL=1 TEST=1 ../au/build.sh
clang++ -std=c++20 -O3 -arch arm64 -mmacosx-version-min=12.0 -fobjc-arc -o ../build/cab_check cab_check.mm \
  -framework Cocoa -framework AudioToolbox -framework AudioUnit -framework CoreAudio
mkdir -p ../shots
../build/cab_check ../build/FrostCab.component ../shots/cab
