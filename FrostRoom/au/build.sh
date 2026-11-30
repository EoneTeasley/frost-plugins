#!/bin/bash
# Build FrostRoom.component (arm64), sign it ad hoc, install it for this user. Its own bundle: never touches another
# plugin's. Never reinstall it while FL Studio is open (that crashed FL once with PedalCircuits).
# NOINSTALL=1 builds without installing. The pictures come from tools/make_art.sh (au/Resources).
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK   # the one SDK (FrostSuite SUITE.md rule 6)
OUT=build/FrostRoom.component
rm -rf build && mkdir -p "$OUT/Contents/MacOS" "$OUT/Contents/Resources"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I../../FrostSuite/third_party -I../src \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp RoomAU.cpp \
  -x objective-c++ -fobjc-arc RoomView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit \
  -framework QuartzCore -framework ImageIO -o "$OUT/Contents/MacOS/FrostRoom"
cp Info.plist "$OUT/Contents/Info.plist"
cp Resources/* "$OUT/Contents/Resources/"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x OsxFL >/dev/null; then
  echo "FL Studio is running: not installing (close it first)"; exit 3; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostRoom.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
