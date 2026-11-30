#!/bin/bash
# Build FrostWah.component (arm64), sign it ad hoc, install it for this user. Its own bundle (FrML / FWah).
# Built against the Frost suite's one AudioUnitSDK and pedal adapter (../../FrostSuite), never a copy.
# NOINSTALL=1 builds only: never reinstall it while FL Studio (pgrep -x OsxFL) has it loaded.
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK
OUT=build-wah/FrostWah.component
rm -rf build-wah && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$SDK/.." \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp WahAU.cpp \
  -x objective-c++ -fobjc-arc WahView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit -o "$OUT/Contents/MacOS/FrostWah"
cp Wah-Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x OsxFL >/dev/null; then echo "FL Studio is running: built only (not installed): $OUT"; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostWah.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
