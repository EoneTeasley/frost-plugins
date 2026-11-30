#!/bin/bash
# Build FrostCab.component (arm64), sign it ad hoc, install it for this user. Its own bundle: never touches another
# Frost component. Against the suite's one AudioUnitSDK (FrostSuite/third_party), never a copy.
# NOINSTALL=1: build only. Never install while FL Studio is running (pgrep -x OsxFL): it may have the bundle loaded.
# TEST=1: also build and run tools/cabtest.cpp first; a red test stops the build.
set -e
cd "$(dirname "$0")"
if [ -n "$TEST" ]; then ../tools/build-cabtest.sh; fi
SDK=../../FrostSuite/third_party/AudioUnitSDK
OUT=../build/FrostCab.component
rm -rf "$OUT" && mkdir -p "$OUT/Contents/MacOS" "$OUT/Contents/Resources"
clang++ -std=c++20 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$SDK"/.. \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp FrostCabAU.cpp \
  -x objective-c++ -fobjc-arc CabView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit \
  -framework QuartzCore -framework ImageIO -o "$OUT/Contents/MacOS/FrostCab"
cp Info.plist "$OUT/Contents/Info.plist"
cp Resources/*.jpg Resources/*.png "$OUT/Contents/Resources/"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x OsxFL >/dev/null; then echo "FL Studio is running: built, NOT installed ($OUT). Install after FL closes."; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostCab.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
