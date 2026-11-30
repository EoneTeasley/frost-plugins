#!/bin/bash
# Build FrostBoothFX.component (arm64): the DJ booth's reverb, chorus and echo as three Audio Units in one bundle.
# Sign it ad hoc and install it for this user. Never install it while FL Studio is running (a reinstall under a
# running FL crashed it once with PedalCircuits; and an FL running before a NEW component appears never loads it).
# NOINSTALL=1 builds without installing.
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK   # the one SDK (FrostSuite/SUITE.md rule 6)
OUT=${OUT:-../build/FrostBoothFX.component}
rm -rf "$OUT" && mkdir -p "$OUT/Contents/MacOS" "$OUT/Contents/Resources"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$SDK/.." \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp BoothAU.cpp \
  -x objective-c++ -fobjc-arc BoothView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit \
  -framework CoreText -framework Accelerate -framework QuartzCore -o "$OUT/Contents/MacOS/FrostBoothFX"
cp Info.plist "$OUT/Contents/Info.plist"
cp ../fonts/Fredoka-600-latin.woff2 ../fonts/OFL-fredoka.txt "$OUT/Contents/Resources/"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x OsxFL >/dev/null; then echo "FL Studio is running: not installing (quit it first)"; exit 3; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostBoothFX.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
