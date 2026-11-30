#!/bin/bash
# Build FrostDumbleSSS.component (arm64), sign it ad hoc, install it for this user. Its own bundle: never touches
# another Frost component. Against the suite's one AudioUnitSDK (FrostSuite/third_party), never a copy.
# NOINSTALL=1: build only. Never install while FL Studio is running (pgrep -x OsxFL): it may have the bundle loaded.
# TEST=1: also build and run tools/dumbletest.cpp (all modes) first; a red test stops the build.
set -e
cd "$(dirname "$0")"
if [ -n "$TEST" ]; then
  mkdir -p build-dumble
  clang++ -std=c++17 -O2 -arch arm64 -Wall ../tools/dumbletest.cpp -o build-dumble/dumbletest
  ./build-dumble/dumbletest all
fi
SDK=../../FrostSuite/third_party/AudioUnitSDK
OUT=build-dumble/FrostDumbleSSS.component
rm -rf "$OUT" && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$SDK"/.. \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp DumbleAU.cpp \
  -x objective-c++ -fobjc-arc DumbleView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit -o "$OUT/Contents/MacOS/FrostDumbleSSS"
cp Dumble-Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x OsxFL >/dev/null; then echo "FL Studio is running: built, NOT installed ($OUT). Install after FL closes."; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostDumbleSSS.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
