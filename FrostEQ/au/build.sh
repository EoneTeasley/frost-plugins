#!/bin/bash
# Build FrostEQ.component (arm64): the Frost EQ Audio Unit with its own drawn window.
# Signs it ad hoc and installs it for this user. CLOSE FL FIRST: reinstalling under a running FL crashed it once.
# NOINSTALL=1 ./build.sh builds without installing.
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK   # the suite's one SDK (FrostSuite/SUITE.md rule 6)
OUT=build/FrostEQ.component
rm -rf build && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I../../FrostSuite/third_party \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp EqAU.cpp \
  -x objective-c++ -fobjc-arc EqView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit -framework Accelerate \
  -o "$OUT/Contents/MacOS/FrostEQ"
cp Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x OsxFL >/dev/null; then echo "FL Studio is running: close it first (save, quit), then install"; exit 2; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostEQ.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
