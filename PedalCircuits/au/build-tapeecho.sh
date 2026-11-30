#!/bin/bash
# Build FrostTapeEcho.component (arm64) against the suite's one AudioUnitSDK, sign it ad hoc, install it for this
# user. Its own bundle. Never reinstall it while FL Studio has it loaded: NOINSTALL=1 builds only.
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK
KIT=../../FrostSuite/kit
OUT=build-tapeecho/FrostTapeEcho.component
rm -rf build-tapeecho && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$SDK/.." -I"$KIT" \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp TapeEchoAU.cpp \
  -x objective-c++ -fobjc-arc TapeEchoView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit -o "$OUT/Contents/MacOS/FrostTapeEcho"
cp TapeEcho-Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x OsxFL >/dev/null; then echo "FL Studio is running: built, NOT installed ($OUT)"; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostTapeEcho.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
