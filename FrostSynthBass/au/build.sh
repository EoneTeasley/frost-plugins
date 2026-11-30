#!/bin/bash
# Build FrostSynthBass.component (arm64), sign it ad hoc and install it for this user. NOINSTALL=1 only builds.
# Replacing a copy FL Studio has loaded has crashed FL, so this refuses while FL has the bundle open.
#   EXTRA=-DSB_TEXT_CONTROL OUT=/some/scratch/FrostSynthBass.component NOINSTALL=1 au/build.sh   builds the window's failing control
set -e
cd "$(dirname "$0")"
SUITE=../../FrostSuite
AUSDK=$SUITE/third_party/AudioUnitSDK
OUT=${OUT:-build/FrostSynthBass.component}
rm -rf "$OUT"
mkdir -p "$OUT/Contents/MacOS"
SDK_SOURCES=""
for f in AUBase AUBuffer AUBufferAllocator AUMIDIBase MusicDeviceBase AUInputElement AUOutputElement AUPlugInDispatch AUScopeElement ComponentBase; do SDK_SOURCES="$SDK_SOURCES $AUSDK/$f.cpp"; done
FRAMEWORKS=""
for f in AudioToolbox AudioUnit CoreAudio CoreFoundation CoreMIDI AppKit QuartzCore Accelerate; do FRAMEWORKS="$FRAMEWORKS -framework $f"; done
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$AUSDK" -I"$SUITE/third_party" \
  $SDK_SOURCES SynthBassAU.cpp -x objective-c++ -fobjc-arc SynthBassView.mm -bundle $FRAMEWORKS -o "$OUT/Contents/MacOS/FrostSynthBass"
cp Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
HOME_COPY="$HOME/Library/Audio/Plug-Ins/Components/FrostSynthBass.component"
# (an FL that was running before the plugin was first installed never loads it, so then the copy can be replaced under it:
# the test is whether FL has the bundle open, not whether FL is running)
FL_PID=$(pgrep -x OsxFL | head -1)
if [ -e "$HOME_COPY" ] && [ -n "$FL_PID" ] && lsof -p "$FL_PID" 2>/dev/null | grep -q "FrostSynthBass.component"; then echo "FL Studio has Frost Synth Bass loaded: close FL first"; exit 3; fi
rm -rf "$HOME_COPY"
cp -R "$OUT" "$HOME_COPY"
echo "built and installed: $HOME_COPY"
