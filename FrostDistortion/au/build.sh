#!/bin/bash
# Build FrostDistortion.component (arm64), sign it ad hoc, install it for this user. Its own bundle: never touches
# another plugin's. Do not reinstall it while FL Studio has it loaded (that crashed FL once with PedalCircuits).
# NOINSTALL=1 builds without installing.
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK   # the suite's one SDK (SUITE.md rule 6); the old own copy is in attic/AudioUnitSDK-own-copy
OUT=build/FrostDistortion.component
rm -rf build && mkdir -p "$OUT/Contents/MacOS" "$OUT/Contents/Resources"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I../../FrostSuite/third_party \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp DistortionAU.cpp \
  -x objective-c++ -fobjc-arc DistortionView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit \
  -framework QuartzCore -framework ImageIO -o "$OUT/Contents/MacOS/FrostDistortion"
cp Info.plist "$OUT/Contents/Info.plist"
cp Resources/stage-calm.jpg Resources/stage-hot.jpg Resources/stage-hell.jpg "$OUT/Contents/Resources/"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x OsxFL >/dev/null; then
  echo "FL Studio is running: not installing (close it first)"; exit 3; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostDistortion.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
