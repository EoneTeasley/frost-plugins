#!/bin/bash
# Build FrostDS1.component (arm64), sign it ad hoc, install it for this user. Its own bundle: never touches another
# pedal's. The plugin is the suite's pedal adapter (FrostSuite/kit/pedal_au.hpp) around src/ds1.hpp (the light engine);
# the SDK is the suite's one copy (FrostSuite/third_party/AudioUnitSDK).
# Do not reinstall it while FL Studio has it loaded (pgrep -x OsxFL): NOINSTALL=1 builds without installing.
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK
OUT=build-ds1/FrostDS1.component
rm -rf build-ds1 && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$SDK/.." \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp DS1AU.cpp \
  -x objective-c++ -fobjc-arc DS1View.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit -o "$OUT/Contents/MacOS/FrostDS1"
cp DS1-Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
nm -gU "$OUT/Contents/MacOS/FrostDS1" | grep -q '_ds1_PedalAUFactory$' || { echo "factory symbol missing"; exit 1; }
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x OsxFL >/dev/null; then echo "FL Studio is running: built, NOT installed (close FL, then run again)"; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostDS1.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
