#!/bin/bash
# After art/trunk/build_trunk.py has rendered art/trunk/out: the window's pictures (JPEG, 2x) into au/art, and where
# things land into au/TrunkLayout.h. The view draws its controls onto those places.
set -e
cd "$(dirname "$0")/../.."
OUT=art/trunk/out; ART=au/art
mkdir -p "$ART"
sips -s format jpeg -s formatOptions 90 "$OUT/backdrop.png" --out "$ART/trunk.jpg" >/dev/null
for f in "$OUT"/cone-*.png; do b=$(basename "$f" .png); sips -s format jpeg -s formatOptions 92 "$f" --out "$ART/$b.jpg" >/dev/null; done
cp "$OUT/knob.png" "$ART/knob.png"     # one iced knob with its see-through edge: the window draws one per control
/usr/bin/python3 - "$OUT/layout.json" au/TrunkLayout.h <<'PY'
import json, sys
L = json.load(open(sys.argv[1])); o = []
o.append("// Made by tools/trunk/make_art.sh from art/trunk/out/layout.json (art/trunk/build_trunk.py): where the trunk picture's")
o.append("// parts land in the window, in points. Do not edit by hand: change the scene and render again.")
o.append("#pragma once")
o.append(f"static const CGFloat kTrunkW = {L['W']}, kTrunkH = {L['H']};")
s = L["subs"]
o.append("struct TrunkSub { CGFloat cx, cy, rx, ry, outer; };")
o.append("static const TrunkSub kTrunkSubs[2] = {" + ", ".join("{%.1f, %.1f, %.1f, %.1f, %.1f}" % (q['cx'], q['cy'], q['rx'], q['ry'], q['outer']) for q in s) + "};")
r = lambda a: "{%.1f, %.1f, %.1f, %.1f}" % tuple(a)
o.append("static const CGFloat kTrunkTitle[4] = " + r(L['title']) + ";   // x0 y0 x1 y1")
o.append("static const CGFloat kTrunkAmp[4] = " + r(L['amp']) + ";")
o.append("static const CGFloat kTrunkLid[4] = " + r(L['lid']) + ";")
o.append("static const CGFloat kTrunkCDs[%d][4] = {" % len(L['cds']) + ", ".join(r(c) for c in L['cds']) + "};   // the labelled CDs' front edges, top first")
o.append("static const CGFloat kTrunkPlate[4] = " + r(L['plate']) + ";   // the licence plate")
o.append("static const CGFloat kTrunkRingMid = %.3f;   // the iced rim's middle, as a share of its outer radius" % L.get('ringMid', 0.86))
o.append("static const CGFloat kTrunkConeCrop[4] = " + r(L['coneCrop']) + ";")
o.append(f"static const int kTrunkConeFrames = {L['coneFrames']};")
open(sys.argv[2], "w").write("\n".join(o) + "\n")
PY
ls -la "$ART"; cat au/TrunkLayout.h
