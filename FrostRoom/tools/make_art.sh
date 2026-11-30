#!/bin/bash
# After art/room/build_room.py has rendered art/room/out: the window's pictures into au/Resources (the room as JPEG, the
# things as PNG with their transparency), and where everything lands into au/RoomLayout.h.
set -e
cd "$(dirname "$0")/.."
OUT=art/room/out; RES=au/Resources
rm -rf "$RES" && mkdir -p "$RES"
sips -s format jpeg -s formatOptions 88 "$OUT/room.png" --out "$RES/room.jpg" >/dev/null
# each layer's edges fade to nothing (its cast shadow is cut by the crop otherwise: a faint rectangle on the curtain),
# and the TV / console / player still frames get a -mask.png: the solid thing only, no shadow, for OFF dimming and hover
/Applications/Blender.app/Contents/Resources/5.3/python/bin/python3.13 - "$OUT" "$RES" <<'PY2'
import sys, glob, os, numpy as np, OpenImageIO as oiio
src, dst = sys.argv[1], sys.argv[2]
for f in sorted(glob.glob(src + "/tv-*.png") + glob.glob(src + "/console-*.png") + glob.glob(src + "/player-*.png")):
    a = oiio.ImageBuf(f).get_pixels(oiio.FLOAT)
    h, w = a.shape[:2]; F = 40.0
    fy = np.clip(np.minimum(np.arange(h), h - 1 - np.arange(h)) / F, 0, 1); fx = np.clip(np.minimum(np.arange(w), w - 1 - np.arange(w)) / F, 0, 1)
    fe = (fy[:, None] * fx[None, :]); fe = fe * fe * (3 - 2 * fe)
    out = a * fe[:, :, None]   # premultiplied: every channel
    name = os.path.basename(f)
    o = oiio.ImageBuf(oiio.ImageSpec(w, h, 4, oiio.UINT8)); o.set_pixels(oiio.ROI(), np.clip(out, 0, 1)); o.write(dst + "/" + name)
    stem = name[:-4]
    if stem.count("-") == 1 or stem.endswith("-0"):
        m = np.clip((a[:, :, 3] - 0.55) / 0.3, 0, 1)
        mk = oiio.ImageBuf(oiio.ImageSpec(w, h, 1, oiio.UINT8)); mk.set_pixels(oiio.ROI(), m[:, :, None].astype(np.float32))
        mk.write(dst + "/" + (stem[:-2] if stem.startswith("player") else stem) + "-mask.png")
print("layers feathered, masks written")
PY2
/usr/bin/python3 - "$OUT/layout.json" au/RoomLayout.h <<'PY'
import json, sys
L = json.load(open(sys.argv[1])); o = []
o.append("// Made by tools/make_art.sh from art/room/out/layout.json (art/room/build_room.py): where the room's things land in")
o.append("// the window, in points (x0 y0 x1 y1 rectangles). Do not edit by hand: change the scene and render again.")
o.append("#pragma once")
o.append(f"static const CGFloat kRoomW = {L['W']}, kRoomH = {L['H']};")
r = lambda a: "{" + ", ".join("%.1f" % v for v in a) + "}"
def rows(name, key, field, n):
    o.append(f"static const CGFloat {name}[{len(L[key])}][{n}] = {{" + ", ".join(r(x[field]) for x in L[key]) + "};")
rows("kTVHit", "tvs", "hit", 4); rows("kTVCrop", "tvs", "crop", 4)
o.append("static const CGFloat kTVScreen[%d][8] = {" % len(L["tvs"]) + ", ".join(r([c for p in x["screen"] for c in p]) for x in L["tvs"]) + "};   // TL TR BR BL")
rows("kConHit", "consoles", "hit", 4); rows("kConCrop", "consoles", "crop", 4)
o.append("static const CGFloat kConLed[%d][2] = {" % len(L["consoles"]) + ", ".join(r(x["leds"][0]) for x in L["consoles"]) + "};")
rows("kPlHit", "players", "hit", 4); rows("kPlCrop", "players", "crop", 4)
o.append("static const CGFloat kPlLed[%d][2] = {" % len(L["players"]) + ", ".join(r(x["leds"][0]) for x in L["players"]) + "};")
o.append("static const int kPlFrames[%d] = {" % len(L["players"]) + ", ".join(str(x["frames"]) for x in L["players"]) + "};")
o.append("static const CGFloat kStandFront[4] = " + r(L["standFront"]) + ";")
s = L["slots"]
o.append("static const CGFloat kSlotX[3] = {%.1f, %.1f, %.1f};   // console, TV, player" % (s["console"][0], s["tv"][0], s["player"][0]))
o.append("static const CGFloat kSlotY = %.1f;" % s["tv"][1])
o.append("static const CGFloat kLava[2] = " + r(L["lava"]) + ";")
open(sys.argv[2], "w").write("\n".join(o) + "\n")
PY
du -sh "$RES"; cat au/RoomLayout.h
