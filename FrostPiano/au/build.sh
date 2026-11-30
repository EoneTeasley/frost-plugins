#!/bin/bash
# Build FrostPiano.component (arm64), sign it ad hoc, install it for this user. Its own bundle: never touches another
# plugin's. A REINSTALL needs FL Studio closed (replacing a loaded plugin has crashed FL); the first install does not.
# NOINSTALL=1 builds without installing. Nothing is bundled here but the code: a piano is numbers (src/pianos.hpp), and a
# recorded piano's notes come from his sample library. The copy for the plugin shop, which carries those notes inside
# itself, is made from this build by tools/ship.sh.
set -e
cd "$(dirname "$0")"
KIT=../../FrostSuite
SDK=$KIT/third_party/AudioUnitSDK   # the one SDK (FrostSuite SUITE.md rule 6)
OUT=${OUT:-build/FrostPiano.component}
rm -rf "$OUT" && mkdir -p "$OUT/Contents/MacOS"
SOURCES=""
for f in AUBase AUBuffer AUBufferAllocator AUMIDIBase MusicDeviceBase AUInputElement AUOutputElement AUPlugInDispatch AUScopeElement ComponentBase; do SOURCES="$SOURCES $SDK/$f.cpp"; done
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$KIT/third_party" \
  $SOURCES PianoAU.cpp -x objective-c++ -fobjc-arc PianoView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework CoreMIDI \
  -framework AppKit -framework QuartzCore -framework Accelerate -o "$OUT/Contents/MacOS/FrostPiano"
cp Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostPiano.component"
if [ -e "$DEST" ] && pgrep -x OsxFL >/dev/null; then
  echo "FL Studio is running and an older Frost Piano is installed: not replacing it (close FL first)"; exit 3; fi
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
