#!/bin/bash
# Build FrostBoothSheet.component (arm64), sign it ad hoc, install it for this user. Its own bundle: never touches another
# plugin's. A REINSTALL needs FL Studio closed (replacing a loaded plugin crashed FL once); the first install does not.
# NOINSTALL=1 builds without installing.
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK   # the one SDK (FrostSuite SUITE.md rule 6)
OUT=build/FrostBoothSheet.component
rm -rf build && mkdir -p "$OUT/Contents/MacOS" "$OUT/Contents/Resources"
clang++ -std=c++17 -O2 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I../../FrostSuite/third_party \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp BoothSheetAU.cpp \
  -x objective-c++ -fobjc-arc BoothSheetView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit \
  -framework QuartzCore -o "$OUT/Contents/MacOS/FrostBoothSheet"
cp Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostBoothSheet.component"
if [ -e "$DEST" ] && pgrep -x OsxFL >/dev/null; then
  echo "FL Studio is running and an older Frost Booth Sheet is installed: not replacing it (close FL first)"; exit 3; fi
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
