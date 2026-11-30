#!/bin/bash
# Build FrostBassMaker.component (arm64), sign it ad hoc, install it for this user. Its own bundle: never touches
# another pedal's. Do not reinstall it while FL Studio has it loaded (that crashed FL once with PedalCircuits).
# NOINSTALL=1 builds without installing. Since 2026-11-22 on the suite adapter, against the suite's AudioUnitSDK.
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK
OUT=build-bass/FrostBassMaker.component
rm -rf build-bass && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$SDK/.." \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp BassAU.cpp \
  -x objective-c++ -fobjc-arc BassView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit -o "$OUT/Contents/MacOS/FrostBassMaker"
cp Bass-Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostBassMaker.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
