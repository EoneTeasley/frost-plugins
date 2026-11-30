#!/bin/bash
# Build FrostChip.component (arm64), sign it ad hoc, install it for this user.
# Do not reinstall it while FL Studio has it loaded (that crashed FL once with another of our plugins).
# NOINSTALL=1 builds without installing.
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK   # the one SDK (FrostSuite/SUITE.md rule 6)
OUT=build/FrostChip.component
rm -rf build && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I../../FrostSuite/third_party \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUMIDIBase.cpp "$SDK"/MusicDeviceBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp ChipAU.cpp \
  -x objective-c++ -fobjc-arc ChipView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework CoreMIDI -framework AppKit -o "$OUT/Contents/MacOS/FrostChip"
cp Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x OsxFL >/dev/null; then echo "FL Studio is running: save and close it first (built, not installed: $OUT)"; exit 1; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostChip.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
