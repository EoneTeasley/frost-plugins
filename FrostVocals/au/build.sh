#!/bin/bash
# Build FrostVocals.component (arm64), sign it ad hoc, install it for this user. Against the suite's one AudioUnitSDK.
# NOINSTALL=1: build only. It will not replace an installed copy while FL Studio (OsxFL) has the bundle open.
# The rack's window is web/ (kept here) in a web view (au/VocalsView.mm). What it draws with is NOT kept here: three.js
# r185 and its GLTFLoader are copied into the bundle from FrostMilano origin/main at build time (SITE_SRC, a FrostMilano
# checkout folder, builds against unlanded files). The two models are web/models/ (Meshy, made for this window).
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK
OUT=${OUT:-build/FrostVocals.component}
WEB="$OUT/Contents/Resources/web"
rm -rf "$OUT" && mkdir -p "$OUT/Contents/MacOS" "$WEB/three/build" "$WEB/three/loaders" "$WEB/three/utils" "$WEB/models"
cp ../web/index.html ../web/page.js "$WEB/" && cp ../web/models/*.glb ../web/models/*.jpg "$WEB/models/"
site() {   # site <path in FrostMilano> <to>
  if [ -n "$SITE_SRC" ]; then cp "$SITE_SRC/$1" "$2"
  else git -C "$HOME/RiderProjects/FrostMilano" show "origin/main:$1" > "$2"; fi
}
site js/vendor/three185/build/three.module.min.js "$WEB/three/build/three.module.min.js"
site js/vendor/three185/build/three.core.min.js "$WEB/three/build/three.core.min.js"
site js/vendor/three185/loaders/GLTFLoader.js "$WEB/three/loaders/GLTFLoader.js"
site js/vendor/three185/utils/BufferGeometryUtils.js "$WEB/three/utils/BufferGeometryUtils.js"
site js/vendor/three185/utils/SkeletonUtils.js "$WEB/three/utils/SkeletonUtils.js"
[ -s "$WEB/three/build/three.module.min.js" ] || { echo "three.js did not copy"; exit 4; }
# every relative import in the copied three.js files must be a file we copied (GLTFLoader needs SkeletonUtils: 2026-11-25)
for f in "$WEB"/three/loaders/*.js "$WEB"/three/utils/*.js "$WEB"/three/build/*.js; do
  for imp in $(grep -oE "from '\.\.?/[^']+'" "$f" | sed -E "s/from '(.*)'/\1/"); do
    [ -s "$(dirname "$f")/$imp" ] || { echo "$f imports $imp, which was not copied"; exit 4; }
  done
done
for m in "$WEB"/models/*.glb; do [ "$(head -c 4 "$m")" = "glTF" ] || { echo "$m is not a model"; exit 4; }; done
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$SDK"/.. \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp VocalsAU.cpp \
  -x objective-c++ -fobjc-arc VocalsView.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework Accelerate \
  -framework AppKit -framework QuartzCore -framework WebKit -o "$OUT/Contents/MacOS/FrostVocals"
cp Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostVocals.component"
FL=$(pgrep -x OsxFL || true)
if [ -n "$FL" ] && [ -e "$DEST" ] && lsof -p "$FL" 2>/dev/null | grep -q "FrostVocals.component"; then echo "FL Studio has the installed copy open: built, NOT installed ($OUT). Install after FL closes."; exit 0; fi
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
