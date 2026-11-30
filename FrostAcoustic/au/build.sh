#!/bin/bash
# Build FrostAcoustic.component (arm64), sign it ad hoc, install it for this user. Its own bundle: never touches another
# plugin's. A REINSTALL needs FL Studio closed (replacing a loaded plugin has crashed FL); the first install does not.
# NOINSTALL=1 builds without installing.
# The window's page is web/ (kept here). What it shows is NOT kept here: three.js r185, its GLTFLoader, js/guitar-neck.js (the
# one copy of how the strings sit on the guitar, shared with Woodshed) and the checkerboard guitar model are copied into the
# bundle from FrostMilano origin/main at build time (SITE_SRC, a FrostMilano checkout folder, builds against unlanded files).
# His recordings are not in the bundle either: the plugin reads them from ~/Music/FL Samples (src/bodies.hpp).
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK   # the one SDK (FrostSuite SUITE.md rule 6)
OUT=build/FrostAcoustic.component
WEB="$OUT/Contents/Resources/web"
rm -rf build && mkdir -p "$OUT/Contents/MacOS" "$WEB/three/build" "$WEB/three/loaders" "$WEB/three/utils"
cp ../web/index.html ../web/page.js "$WEB/"
site() {   # site <path in FrostMilano> <to>
  if [ -n "$SITE_SRC" ]; then cp "$SITE_SRC/$1" "$2"
  else git -C "$HOME/RiderProjects/FrostMilano" show "origin/main:$1" > "$2"; fi
}
site js/vendor/three185/build/three.module.min.js "$WEB/three/build/three.module.min.js"
site js/vendor/three185/build/three.core.min.js "$WEB/three/build/three.core.min.js"
site js/vendor/three185/loaders/GLTFLoader.js "$WEB/three/loaders/GLTFLoader.js"
site js/vendor/three185/utils/BufferGeometryUtils.js "$WEB/three/utils/BufferGeometryUtils.js"
site js/vendor/three185/utils/SkeletonUtils.js "$WEB/three/utils/SkeletonUtils.js"
site js/guitar-neck.js "$WEB/guitar-neck.js"
site elgin-astra/assets/keepsakes/checkerboard-guitar.glb "$WEB/checkerboard-guitar.glb"
grep -q "export function stringLayout" "$WEB/guitar-neck.js" || { echo "that guitar-neck.js has no stringLayout: land it first or set SITE_SRC"; exit 4; }
[ "$(head -c 4 "$WEB/checkerboard-guitar.glb")" = "glTF" ] || { echo "the guitar model did not copy"; exit 4; }
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I../../FrostSuite/third_party \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUMIDIBase.cpp "$SDK"/MusicDeviceBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp AcousticAU.cpp \
  -x objective-c++ -fobjc-arc AcousticView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework CoreMIDI -framework AppKit \
  -framework QuartzCore -framework WebKit -o "$OUT/Contents/MacOS/FrostAcoustic"
cp Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostAcoustic.component"
# SUITE.md: never reinstall while FL has it LOADED (the same guard as Frost Vocals: FL running with it unloaded is fine)
FL=$(pgrep -x OsxFL || true)
if [ -n "$FL" ] && [ -e "$DEST" ] && lsof -p "$FL" 2>/dev/null | grep -q "FrostAcoustic.component"; then
  echo "FL Studio has the installed Frost Acoustic open: not replacing it (close FL first)"; exit 3; fi
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
