# Put a room together from the rendered layers the way the window does (room, then TV, console, player at their crops),
# to look at the art without FL. Run with Blender's Python (it has numpy and OpenImageIO):
#   /Applications/Blender.app/Contents/Resources/5.3/python/bin/python3.13 tools/compose.py art/room/out OUT.png tv console player [frame]
# tv / console / player are numbers, or -1 for nothing in that spot.
import sys, json, numpy as np, OpenImageIO as oiio

def load(path):
    b = oiio.ImageBuf(path); a = b.get_pixels(oiio.FLOAT)
    if a.shape[2] == 3: a = np.concatenate([a, np.ones(a.shape[:2] + (1,), np.float32)], 2)
    return a

out_dir, dst = sys.argv[1], sys.argv[2]
tv, con, pl = int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5])
frame = int(sys.argv[6]) if len(sys.argv) > 6 else 0
L = json.load(open(out_dir + "/layout.json"))
img = load(out_dir + "/room.png")[:, :, :3].copy()
def over(path, crop):
    a = load(path); x, y = int(crop[0]) * 2, int(crop[1]) * 2
    h, w = a.shape[:2]; h = min(h, img.shape[0] - y); w = min(w, img.shape[1] - x)
    a = a[:h, :w]; al = a[:, :, 3:4]
    # Blender writes premultiplied colour with a transparent film
    img[y:y + h, x:x + w] = a[:, :, :3] + img[y:y + h, x:x + w] * (1 - al)
if tv >= 0: over(f"{out_dir}/tv-{tv}.png", L["tvs"][tv]["crop"])
if con >= 0: over(f"{out_dir}/console-{con}.png", L["consoles"][con]["crop"])
if pl >= 0: over(f"{out_dir}/player-{pl}-{frame}.png", L["players"][pl]["crop"])
o = oiio.ImageBuf(oiio.ImageSpec(img.shape[1], img.shape[0], 3, oiio.UINT8)); o.set_pixels(oiio.ROI(), np.clip(img, 0, 1))
o.write(dst)
print("wrote", dst)
