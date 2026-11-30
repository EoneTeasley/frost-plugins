#!/bin/bash
# Build PedalCircuits.component (arm64): one Audio Unit, octaves -> Blue Box fuzz -> Phase 90 with its own drawn window.
# Since 2026-11-22 the light engine (src/bluebox90.hpp) on the suite adapter, against the suite's AudioUnitSDK.
# Signs it ad hoc and installs it for this user. CLOSE FL FIRST: reinstalling under a running FL crashed it once.
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK
OUT=build/PedalCircuits.component
rm -rf build && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$SDK/.." \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp PedalAU.cpp \
  -x objective-c++ -fobjc-arc PedalView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit -o "$OUT/Contents/MacOS/PedalCircuits"
cp Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/PedalCircuits.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
