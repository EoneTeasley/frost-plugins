#!/bin/bash
# Build FrostAcousticBass.component (arm64), sign it ad hoc, install it for this user. Its own bundle. A REINSTALL needs FL
# Studio closed (replacing a loaded plugin has crashed FL); the first install does not. NOINSTALL=1 only builds;
# OUT=<path> builds somewhere else (the host test's control builds), EXTRA=<flags> adds compiler flags.
set -e
cd "$(dirname "$0")"
KIT=../../FrostSuite; SDK=$KIT/third_party/AudioUnitSDK; OUT=${OUT:-build/FrostAcousticBass.component}
rm -rf "$OUT" && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$KIT/third_party" \
  "$SDK"/{AUBase,AUBuffer,AUBufferAllocator,AUMIDIBase,MusicDeviceBase,AUInputElement,AUOutputElement,AUPlugInDispatch,AUScopeElement,ComponentBase}.cpp \
  AcousticBassAU.cpp -x objective-c++ -fobjc-arc AcousticBassView.mm -bundle \
  -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework CoreMIDI -framework AppKit -framework QuartzCore -framework Accelerate \
  -o "$OUT/Contents/MacOS/FrostAcousticBass"
cp Info.plist "$OUT/Contents/Info.plist" && printf 'BNDL????' > "$OUT/Contents/PkgInfo" && codesign --force --sign - "$OUT"
[ -n "$NOINSTALL" ] && { echo "built (not installed): $OUT"; exit 0; }
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostAcousticBass.component"
# SUITE.md: never replace a component FL has LOADED. FL running is not enough to refuse: until a channel uses it, FL holds no
# handle to it (lsof on FL finds the bundle only once it is loaded; a control: lsof finds FL's other open .component files).
for FL in $(pgrep -x OsxFL); do
  if [ -e "$DEST" ] && lsof -p "$FL" 2>/dev/null | grep -q "FrostAcousticBass.component"; then
    echo "FL Studio (pid $FL) has Frost Acoustic Bass loaded: close FL first"; exit 3; fi
done
rm -rf "$DEST" && cp -R "$OUT" "$DEST" && echo "built and installed: $DEST"
