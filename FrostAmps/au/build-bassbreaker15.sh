#!/bin/bash
# Build FrostBassbreaker15.component (arm64), sign it ad hoc, install it for this user. Its own bundle: never touches
# another Frost component. Against the suite's one AudioUnitSDK (FrostSuite/third_party), never a copy.
# NOINSTALL=1: build only. Never install while FL Studio is running (pgrep -x OsxFL): it may have the bundle loaded.
# TEST=1: also build and run tools/bassbreaker15test.cpp first; a red test stops the build.
set -e
cd "$(dirname "$0")"
if [ -n "$TEST" ]; then
  mkdir -p build-bassbreaker15
  clang++ -std=c++17 -O3 -fno-math-errno -arch arm64 -I../../FrostSuite/kit ../tools/bassbreaker15test.cpp -o build-bassbreaker15/bassbreaker15test
  ./build-bassbreaker15/bassbreaker15test
fi
SDK=../../FrostSuite/third_party/AudioUnitSDK
OUT=build-bassbreaker15/FrostBassbreaker15.component
rm -rf "$OUT" && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$SDK"/.. \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp Bassbreaker15AU.cpp \
  -x objective-c++ -fobjc-arc Bassbreaker15View.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit -o "$OUT/Contents/MacOS/FrostBassbreaker15"
cp Bassbreaker15-Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x OsxFL >/dev/null; then echo "FL Studio is running: built, NOT installed ($OUT). Install after FL closes."; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostBassbreaker15.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
