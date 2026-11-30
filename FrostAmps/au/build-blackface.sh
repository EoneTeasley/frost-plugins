#!/bin/bash
# Build FrostBlackface.component (arm64), sign it ad hoc, install it for this user. Its own bundle: never touches
# another Frost component. Against the suite's one AudioUnitSDK (FrostSuite/third_party), never a copy.
# NOINSTALL=1: build only. Never install while FL Studio is running (pgrep -x OsxFL): it may have the bundle loaded.
# TEST=1: also build and run tools/blackfacetest.cpp first; a red test stops the build.
set -e
cd "$(dirname "$0")"
if [ -n "$TEST" ]; then
  mkdir -p build-blackface
  clang++ -std=c++17 -O3 -arch arm64 -Wall ../tools/blackfacetest.cpp -o build-blackface/blackfacetest
  ./build-blackface/blackfacetest
fi
SDK=../../FrostSuite/third_party/AudioUnitSDK
OUT=build-blackface/FrostBlackface.component
rm -rf "$OUT" && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$SDK"/.. \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp BlackfaceAU.cpp \
  -x objective-c++ -fobjc-arc BlackfaceView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit -o "$OUT/Contents/MacOS/FrostBlackface"
cp Blackface-Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x OsxFL >/dev/null; then echo "FL Studio is running: built, NOT installed ($OUT). Install after FL closes."; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostBlackface.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
