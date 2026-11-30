#!/bin/bash
# After art/build_cab.py has rendered art/out: the window's pictures into au/Resources (the three stage walls as JPEG,
# every head, cabinet and pedal as PNG with its transparency, its edges faded so a cut shadow leaves no rectangle) and
# where everything lands into au/CabLayout.h.
#   /Applications/Blender.app/Contents/MacOS/Blender -b -P art/build_cab.py -- art/out 128 && tools/make_art.sh
set -e
cd "$(dirname "$0")/.."
OUT=art/out; RES=au/Resources
rm -rf "$RES" && mkdir -p "$RES"
for t in hendrix blues oasis; do sips -s format jpeg -s formatOptions 88 "concept/walls/$t.png" --out "$RES/wall-$t.jpg" >/dev/null; done
/Applications/Blender.app/Contents/Resources/5.3/python/bin/python3.13 - "$OUT" "$RES" <<'PY'
import sys, glob, os, numpy as np, OpenImageIO as oiio
src, dst = sys.argv[1], sys.argv[2]
n = 0
for f in sorted(glob.glob(src + "/cab-*.png") + glob.glob(src + "/head-*.png") + glob.glob(src + "/pedal-*.png")):
    a = oiio.ImageBuf(f).get_pixels(oiio.FLOAT)
    h, w = a.shape[:2]; F = 30.0
    fy = np.clip(np.minimum(np.arange(h), h - 1 - np.arange(h)) / F, 0, 1); fx = np.clip(np.minimum(np.arange(w), w - 1 - np.arange(w)) / F, 0, 1)
    fe = fy[:, None] * fx[None, :]; fe = fe * fe * (3 - 2 * fe)
    o = oiio.ImageBuf(oiio.ImageSpec(w, h, 4, oiio.UINT8)); o.set_pixels(oiio.ROI(), np.clip(a * fe[:, :, None], 0, 1)); o.write(dst + "/" + os.path.basename(f)); n += 1
print(n, "pictures feathered")
PY
/usr/bin/python3 - "$OUT/layout.json" au/CabLayout.h <<'PY'
import json, sys
L = json.load(open(sys.argv[1])); o = []
r = lambda a: "{" + ", ".join("%.1f" % v for v in a) + "}"
o.append("// Made by tools/make_art.sh from art/out/layout.json (art/build_cab.py): where each picture lands in the window, in")
o.append("// points (x0 y0 x1 y1). Do not edit by hand: change the scene and render again.")
o.append("#pragma once")
o.append(f"static constexpr CGFloat kArtW = {L['W']}, kArtH = {L['H']};")
nc = len(L["cabs"]); ns = len(L["heads"][0]["on"])
o.append(f"static const int kCabArtCount = {nc}, kSeatCount = {ns};   // cabinets drawn; seats = those cabinets' tops + the floor")
o.append("static const char *const kCabArtKey[%d] = {%s};" % (nc, ", ".join('"%s"' % c["key"] for c in L["cabs"])))
o.append("static const CGFloat kCabCrop[%d][4] = {%s};" % (nc, ", ".join(r(c["crop"]) for c in L["cabs"])))
o.append("static const CGFloat kCabHit[%d][4] = {%s};" % (nc, ", ".join(r(c["hit"]) for c in L["cabs"])))
nh = len(L["heads"])
o.append("static const CGFloat kHeadCrop[%d][%d][4] = {%s};" % (nh, ns, ", ".join("{" + ", ".join(r(s["crop"]) for s in h["on"]) + "}" for h in L["heads"])))
o.append("static const CGFloat kHeadHit[%d][%d][4] = {%s};" % (nh, ns, ", ".join("{" + ", ".join(r(s["hit"]) for s in h["on"]) + "}" for h in L["heads"])))
np_ = len(L["pedals"])
o.append("static const int kPedalArtCount = %d;" % np_)
o.append("static const char *const kPedalArtCode[%d] = {%s};" % (np_, ", ".join('"%s"' % p["code"] for p in L["pedals"])))
o.append("static const CGFloat kPedalCrop[%d][4] = {%s};   // in the pedal camera's frame" % (np_, ", ".join(r(p["crop"]) for p in L["pedals"])))
o.append("static const CGFloat kPedalHit[%d][4] = {%s};" % (np_, ", ".join(r(p["hit"]) for p in L["pedals"])))
o.append("static const CGFloat kPedalAnchor[2] = %s;   // the pedals' front edge, centre, in that frame" % r(L["pedalAnchor"]))
o.append("static const CGFloat kStageFloorY = %.1f;" % L["floorY"])
open(sys.argv[2], "w").write("\n".join(o) + "\n"); print("wrote", sys.argv[2])
PY
du -sh "$RES"
