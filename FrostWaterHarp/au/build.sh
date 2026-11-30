#!/bin/bash
# Build FrostWaterHarp.component (arm64), sign it ad hoc, install it for this user.
# Never install while FL Studio is running: a running FL never takes new plugin code, and replacing a loaded plugin
# under it crashed FL once with another of our plugins. NOINSTALL=1 builds without installing.
# The window's pictures come from tools/make_art.py (run it after changing concept/empty-plate.png).
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK   # the one SDK (FrostSuite/SUITE.md rule 6)
OUT=build/FrostWaterHarp.component
rm -rf build && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$SDK/.." \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUMIDIBase.cpp "$SDK"/MusicDeviceBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp FrostWaterHarpAU.cpp \
  -x objective-c++ -fobjc-arc FrostWaterHarpView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework CoreMIDI \
  -framework AppKit -framework SceneKit -framework Accelerate -o "$OUT/Contents/MacOS/FrostWaterHarp"
cp Info.plist "$OUT/Contents/Info.plist"
mkdir -p "$OUT/Contents/Resources" && cp art/*.jpg "$OUT/Contents/Resources/"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x OsxFL >/dev/null; then echo "FL Studio is running: save and close it first (built, not installed: $OUT)"; exit 1; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostWaterHarp.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
