#!/bin/bash
# Build FrostVoiceBooth.component (arm64), sign it ad hoc, install it for this user. Its own bundle: never touches another
# plugin's. A REINSTALL needs FL Studio closed (replacing a loaded plugin crashed FL once); the first install does not.
# NOINSTALL=1 builds without installing.
# The booth itself (server.mjs, index.html, situations.json) is NOT kept here: it is the ONE voice booth in FrostMilano,
# elgin-astra/scripts/voice-booth, copied into the bundle's Resources at build time from origin/main (or from BOOTH_SRC, a
# folder, to build against an unlanded change). Rebuild to take a newer booth.
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK   # the one SDK (FrostSuite SUITE.md rule 6)
OUT=build/FrostVoiceBooth.component
rm -rf build && mkdir -p "$OUT/Contents/MacOS" "$OUT/Contents/Resources/voice-booth"
for f in server.mjs index.html situations.json; do
  if [ -n "$BOOTH_SRC" ]; then cp "$BOOTH_SRC/$f" "$OUT/Contents/Resources/voice-booth/$f"
  else git -C "$HOME/RiderProjects/FrostMilano" show "origin/main:elgin-astra/scripts/voice-booth/$f" > "$OUT/Contents/Resources/voice-booth/$f"; fi
done
grep -q "IN FL STUDIO" "$OUT/Contents/Resources/voice-booth/index.html" || { echo "that booth has no FL STUDIO mode (index.html): land it first or set BOOTH_SRC"; exit 4; }
clang++ -std=c++17 -O2 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I../../FrostSuite/third_party \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp VoiceBoothAU.cpp \
  -x objective-c++ -fobjc-arc VoiceBoothView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit \
  -framework QuartzCore -framework WebKit -o "$OUT/Contents/MacOS/FrostVoiceBooth"
cp Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostVoiceBooth.component"
# SUITE.md: never reinstall while FL has it LOADED (the same guard as Frost Vocals: FL running with it unloaded is fine)
FL=$(pgrep -x OsxFL || true)
if [ -n "$FL" ] && [ -e "$DEST" ] && lsof -p "$FL" 2>/dev/null | grep -q "FrostVoiceBooth.component"; then
  echo "FL Studio has the installed Frost Voice Booth open: not replacing it (close FL first)"; exit 3; fi
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
