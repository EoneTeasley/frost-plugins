#!/bin/bash
# Build FrostTrap.component (arm64), sign it ad hoc, install it for this user.
# Never reinstall while FL Studio is running (FL keeps the old code until it restarts, and a swap under it has crashed FL).
# NOINSTALL=1 builds without installing.
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK    # the one SDK (FrostSuite/SUITE.md rule 6)
OUT=build/FrostTrap.component
rm -rf build && mkdir -p "$OUT/Contents/MacOS" "$OUT/Contents/Resources"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I../../FrostSuite/third_party \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUMIDIBase.cpp "$SDK"/MusicDeviceBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp TrapAU.cpp \
  -x objective-c++ -fobjc-arc TrapView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework CoreMIDI -framework AppKit -framework UniformTypeIdentifiers -o "$OUT/Contents/MacOS/FrostTrap"
cp Info.plist "$OUT/Contents/Info.plist"
[ -f ../art/background.jpg ] && cp ../art/background.jpg "$OUT/Contents/Resources/background.jpg"
[ -d ../kits ] && cp -R ../kits "$OUT/Contents/Resources/kits"     # the record rhythms' own drums and 808 (src/record_kits.hpp)
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x "FL Studio" >/dev/null || pgrep -f "FL Studio 2026.app/Contents/MacOS" >/dev/null; then echo "FL Studio is running: not installing (close FL first)"; exit 3; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostTrap.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
