# The window's pictures, from the painted plate (concept/empty-plate.png, 1536 x 1024):
#   au/art/plate.jpg     the whole plate (the frame, the knobs, the moons)
#   au/art/backdrop.jpg  the scene's opening cut out (drawn behind the 3D harp, pixel for pixel)
#   au/art/env.jpg       a 2:1 panorama made from the plate's sky and shore, for the ice's reflections
# Run with Blender's Python (it has numpy + OpenImageIO):  <blender python> -I tools/make_art.py
import os, numpy as np, OpenImageIO as oiio
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(here)
src = oiio.ImageBuf(os.path.join(root, 'concept/empty-plate.png')).get_pixels(oiio.FLOAT)[..., :3]
def write(a, name, q=92):
    b = oiio.ImageBuf(oiio.ImageSpec(a.shape[1], a.shape[0], 3, oiio.UINT8)); b.set_pixels(oiio.ROI(), np.clip(a, 0, 1).astype(np.float32))
    b.specmod().attribute('Compression', 'jpeg:%d' % q); b.write(os.path.join(root, 'au/art', name)); print('wrote', name, a.shape[1], 'x', a.shape[0])
os.makedirs(os.path.join(root, 'au/art'), exist_ok=True)
write(src, 'plate.jpg')
x0, y0, x1, y1 = 180, 72, 1356, 750          # = kOpenP in au/FrostWaterHarpView.mm
write(src[y0:y1, x0:x1], 'backdrop.jpg')
scene = src[y0:y1, x0:x1]
# panorama: the scene mirrored side to side twice round, stretched to 2:1, the bottom half a darkened copy (the shore)
row = np.concatenate([scene, scene[:, ::-1]], axis=1)
H = row.shape[1] // 2
idx = (np.arange(H) * row.shape[0] / H).astype(int)
pano = row[idx]
pano[H // 2:] *= 0.55
write(pano, 'env.jpg', 85)
