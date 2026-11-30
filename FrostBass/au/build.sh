#!/bin/bash
# Build FrostFunkBass.component (arm64), sign it ad hoc, install it for this user. Its own bundle. A REINSTALL needs FL
# Studio closed (replacing a loaded plugin has crashed FL); the first install does not. NOINSTALL=1 only builds.
set -e
cd "$(dirname "$0")"
KIT=../../FrostSuite; SDK=$KIT/third_party/AudioUnitSDK; OUT=${OUT:-build/FrostFunkBass.component}   # OUT: tools build the text control elsewhere
rm -rf "$OUT" && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$KIT/third_party" \
  "$SDK"/{AUBase,AUBuffer,AUBufferAllocator,AUMIDIBase,MusicDeviceBase,AUInputElement,AUOutputElement,AUPlugInDispatch,AUScopeElement,ComponentBase}.cpp \
  BassAU.cpp -x objective-c++ -fobjc-arc BassView.mm -bundle \
  -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework CoreMIDI -framework AppKit -framework QuartzCore -framework Accelerate \
  -o "$OUT/Contents/MacOS/FrostFunkBass"
cp Info.plist "$OUT/Contents/Info.plist" && printf 'BNDL????' > "$OUT/Contents/PkgInfo" && codesign --force --sign - "$OUT"
[ -n "$NOINSTALL" ] && { echo "built (not installed): $OUT"; exit 0; }
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostFunkBass.component"
if [ -e "$DEST" ] && pgrep -x OsxFL >/dev/null; then echo "FL Studio is running and an older Frost Funk Bass is installed: close FL first"; exit 3; fi
rm -rf "$DEST" && cp -R "$OUT" "$DEST" && echo "built and installed: $DEST"
