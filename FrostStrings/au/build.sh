#!/bin/bash
# Build FrostStrings.component (arm64), sign it ad hoc and install it for this user. NOINSTALL=1 only builds.
# It never replaces a copy FL Studio has open (that has crashed FL): it checks FL's open files by its process id.
#   EXTRA=-DFS_TEXT_CONTROL OUT=/some/scratch/FrostStrings.component NOINSTALL=1 au/build.sh   the window's failing control
set -e
cd "$(dirname "$0")"
NAME=FrostStrings
SUITE=../../FrostSuite
AUSDK=$SUITE/third_party/AudioUnitSDK
OUT=${OUT:-build/$NAME.component}
BIN="$OUT/Contents/MacOS"
rm -rf "$OUT"; mkdir -p "$BIN"
SDK=$(printf "$AUSDK/%s.cpp " AUBase AUBuffer AUBufferAllocator AUMIDIBase MusicDeviceBase AUInputElement AUOutputElement AUPlugInDispatch AUScopeElement ComponentBase)
LINK=$(printf -- "-framework %s " AudioToolbox AudioUnit CoreAudio CoreFoundation CoreMIDI AppKit QuartzCore Accelerate)
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$AUSDK" -I"$SUITE/third_party" \
  $SDK StringsAU.cpp -x objective-c++ -fobjc-arc StringsView.mm -bundle $LINK -o "$BIN/$NAME"
cp Info.plist "$OUT/Contents/Info.plist"
mkdir -p "$OUT/Contents/Resources"; cp res/vista.png "$OUT/Contents/Resources/vista.png"   # the stone world in the window
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
[ -n "$NOINSTALL" ] && { echo "built (not installed): $OUT"; exit 0; }
INSTALLED="$HOME/Library/Audio/Plug-Ins/Components/$NAME.component"
FL=$(pgrep -x OsxFL | head -1 || true)
if [ -n "$FL" ] && [ -e "$INSTALLED" ] && lsof -p "$FL" 2>/dev/null | grep -q "$NAME.component"; then
  echo "FL Studio (pid $FL) has Frost Strings open: close FL first"; exit 3
fi
rm -rf "$INSTALLED"
cp -R "$OUT" "$INSTALLED"
echo "built and installed: $INSTALLED"
