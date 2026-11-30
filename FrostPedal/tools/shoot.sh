#!/bin/bash
# Photographs the pedal's page at a phone's size: tools/shoot.sh <url> <width> <height> <out.png>
# The page is put in a frame of exactly that size, because a desktop browser window cannot be made 390 wide.
# Uses Chrome for Testing (never the real Google Chrome), hidden and muted.
set -e
URL="$1"; W="$2"; H="$3"; OUT="$4"
CFT=$(ls -d "$HOME"/.cache/puppeteer/chrome/mac_arm-*/chrome-mac-arm64/Google\ Chrome\ for\ Testing.app/Contents/MacOS/Google\ Chrome\ for\ Testing | tail -1)
TMP=$(mktemp -d)
cat > "$TMP/frame.html" <<HTML
<!doctype html><meta charset="utf-8"><style>html,body{margin:0;height:100%;background:#f0f}body{display:grid;place-items:center}iframe{display:block;border:0;width:${W}px;height:${H}px}</style>
<iframe src="${URL}"></iframe>
HTML
"$CFT" --headless=new --use-mock-keychain --disable-gpu --hide-scrollbars --mute-audio --user-data-dir="$TMP/profile" \
  --force-device-scale-factor=2 --window-size=$((W > 500 ? W : 500)),$((H > 500 ? H : 500)) --virtual-time-budget=5000 \
  --screenshot="$TMP/full.png" "file://$TMP/frame.html" >/dev/null 2>&1
sips -c $((H * 2)) $((W * 2)) "$TMP/full.png" --out "$OUT" >/dev/null   # the frame is centred, and sips crops from the centre
rm -rf "$TMP"
echo "$OUT"
