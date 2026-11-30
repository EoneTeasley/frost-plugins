# FROST ROOM's window: his room (his photos, 2026-11-20) built in Blender from primitives. His pick: "3D render (Blender)".
# A walnut mid-century TV stand with two cane drawers and an open shelf, a black curtain behind it, pink-white walls with
# two painted records and an orange poster, a checkered shag rug, a lava lamp, a checkered cloth on the right of the stand,
# a stack of game cases. On the stand: the GAME CONSOLE on the left, the TV in the middle, the PLAYER on the right.
#
#   /Applications/Blender.app/Contents/MacOS/Blender -b -P art/room/build_room.py -- art/room/out [samples] [--layout-only] [--only NAME]
#
# Writes (2x for a Retina screen; the window is 1280 x 800 points):
#   room.png                       the room with nothing in the three spots
#   tv-<k>.png, console-<k>.png    each thing alone, cut to its own rectangle, transparent round it (its shadow kept)
#   player-<k>-<f>.png             each player, frame f of its spin (the record, the tape's reels, the CD)
#   layout.json                    where each picture goes, its click area, the TV screens' corners, the lights
#   room.blend                     the scene
# Everything is built here from primitives: no downloaded models, no logos, no copied art (the poster and the painted
# records are made-up patterns, not the ones on his wall).
import bpy, bmesh, math, json, os, sys, random
from mathutils import Vector, Matrix, Euler
from bpy_extras.object_utils import world_to_camera_view

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
pos = [a for a in argv if not a.startswith("--")]
OUT = os.path.abspath(pos[0] if pos else "art/room/out")
SAMPLES = int(pos[1]) if len(pos) > 1 else 128
ONLY = argv[argv.index("--only") + 1] if "--only" in argv else None
os.makedirs(OUT, exist_ok=True)
W, H = 1280, 800
TOP = 0.53                     # the stand's top
SPIN = {"vinyl": 12, "tape": 8, "cd": 12}

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
random.seed(7)

# ------------------------------------------------------------------ materials
def mat(name, **k):
    m = bpy.data.materials.new(name); m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    for key, v in k.items():
        p.inputs[key].default_value = v
    return m

def rgb(h):
    h = h.lstrip("#"); c = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return tuple((x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4) for x in c) + (1,)

def plastic(name, col, rough=0.45, **k):
    return mat(name, **{"Base Color": col, "Roughness": rough, **k})

def emit(name, col, strength):
    m = mat(name, **{"Base Color": (0, 0, 0, 1), "Emission Color": col, "Emission Strength": strength}); return m

def ramp_mat(name, stops, tex="noise", scale=4.0, rough=0.6, bump=0.0, coords="Object", extra=None):
    """a colour ramp over a procedural texture"""
    m = mat(name, Roughness=rough); nt = m.node_tree; p = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    if tex == "noise":
        t = nt.nodes.new("ShaderNodeTexNoise"); t.inputs["Scale"].default_value = scale; t.inputs["Detail"].default_value = 8
        fac = t.outputs["Fac"]
    elif tex == "wave":
        t = nt.nodes.new("ShaderNodeTexWave"); t.inputs["Scale"].default_value = scale; t.inputs["Distortion"].default_value = 6
        t.inputs["Detail"].default_value = 4; fac = t.outputs["Fac"]
    elif tex == "voronoi":
        t = nt.nodes.new("ShaderNodeTexVoronoi"); t.inputs["Scale"].default_value = scale; fac = t.outputs["Distance"]
    elif tex == "magic":
        t = nt.nodes.new("ShaderNodeTexMagic"); t.inputs["Scale"].default_value = scale; t.turbulence_depth = 4; fac = t.outputs["Fac"]
    nt.links.new(tc.outputs[coords], t.inputs["Vector"])
    if extra: extra(t)
    r = nt.nodes.new("ShaderNodeValToRGB"); cr = r.color_ramp
    cr.elements[0].position, cr.elements[0].color = stops[0]
    cr.elements[1].position, cr.elements[1].color = stops[-1]
    for pos_, col in stops[1:-1]:
        e = cr.elements.new(pos_); e.color = col
    nt.links.new(fac, r.inputs["Fac"]); nt.links.new(r.outputs["Color"], p.inputs["Base Color"])
    if bump:
        b = nt.nodes.new("ShaderNodeBump"); b.inputs["Strength"].default_value = bump
        nt.links.new(fac, b.inputs["Height"]); nt.links.new(b.outputs["Normal"], p.inputs["Normal"])
    return m

walnut = ramp_mat("walnut", [(0.0, rgb("3d2414")), (0.5, rgb("57351d")), (1.0, rgb("432816"))], tex="wave", scale=9.0, rough=0.42)
walnut.node_tree.nodes["Wave Texture"].bands_direction = 'X'
walnut_dark = ramp_mat("walnut dark", [(0.0, rgb("24150c")), (1.0, rgb("3f2615"))], tex="wave", scale=3.0, rough=0.5)

def cane_mat():
    m = mat("cane", Roughness=0.8); nt = m.node_tree; p = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    chk = nt.nodes.new("ShaderNodeTexChecker"); chk.inputs["Scale"].default_value = 160
    chk.inputs["Color1"].default_value = rgb("c9ab7c"); chk.inputs["Color2"].default_value = rgb("a8865a")
    nt.links.new(tc.outputs["Object"], chk.inputs["Vector"]); nt.links.new(chk.outputs["Color"], p.inputs["Base Color"])
    b = nt.nodes.new("ShaderNodeBump"); b.inputs["Strength"].default_value = 0.6
    nt.links.new(chk.outputs["Fac"], b.inputs["Height"]); nt.links.new(b.outputs["Normal"], p.inputs["Normal"])
    return m
cane = cane_mat()

def checker_mat(name, scale, c1, c2, shag=0.0, rough=0.9):
    m = mat(name, Roughness=rough); nt = m.node_tree; p = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    chk = nt.nodes.new("ShaderNodeTexChecker"); chk.inputs["Scale"].default_value = scale
    chk.inputs["Color1"].default_value = c1; chk.inputs["Color2"].default_value = c2
    if shag:
        # wobble the squares' edges like long pile, and give the pile a rough bump and sheen
        nz = nt.nodes.new("ShaderNodeTexNoise"); nz.inputs["Scale"].default_value = 60; nz.inputs["Detail"].default_value = 10
        nt.links.new(tc.outputs["Object"], nz.inputs["Vector"])
        mx = nt.nodes.new("ShaderNodeMix"); mx.data_type = 'VECTOR'; mx.inputs["Factor"].default_value = 0.03
        nt.links.new(tc.outputs["Object"], mx.inputs[4]); nt.links.new(nz.outputs["Color"], mx.inputs[5])
        nt.links.new(mx.outputs[1], chk.inputs["Vector"])
        hair = nt.nodes.new("ShaderNodeTexNoise"); hair.inputs["Scale"].default_value = 900; hair.inputs["Detail"].default_value = 4
        nt.links.new(tc.outputs["Object"], hair.inputs["Vector"])
        b = nt.nodes.new("ShaderNodeBump"); b.inputs["Strength"].default_value = shag
        nt.links.new(hair.outputs["Fac"], b.inputs["Height"]); nt.links.new(b.outputs["Normal"], p.inputs["Normal"])
        p.inputs["Sheen Weight"].default_value = 0.25
    else:
        nt.links.new(tc.outputs["Object"], chk.inputs["Vector"])
    nt.links.new(chk.outputs["Color"], p.inputs["Base Color"])
    return m

rug = checker_mat("rug", 7.0, rgb("ece9e4"), rgb("080808"), shag=0.9, rough=1.0)
cloth = checker_mat("cloth", 30.0, rgb("e8e6e0"), rgb("141414"), rough=0.85)
wall = plastic("wall", rgb("e9cfcf"), 0.9)
velvet = mat("curtain", **{"Base Color": rgb("060506"), "Roughness": 0.9, "Sheen Weight": 0.25, "Sheen Roughness": 0.5})
black = plastic("black plastic", rgb("161616"), 0.4)
black_matte = plastic("black matte", rgb("121212"), 0.75)
charcoal = plastic("charcoal", rgb("2a2a2c"), 0.45)
grey_l = plastic("light grey", rgb("b9b7b2"), 0.5)
grey_m = plastic("mid grey", rgb("8d8c88"), 0.5)
grey_d = plastic("dark grey", rgb("4a4a4a"), 0.5)
silver = mat("silver", **{"Base Color": rgb("c9c9cc"), "Metallic": 1.0, "Roughness": 0.28})
chrome = mat("chrome", **{"Base Color": rgb("e6e6ea"), "Metallic": 1.0, "Roughness": 0.08})
glass_dark = mat("screen glass", **{"Base Color": rgb("0c0e0f"), "Roughness": 0.08, "Coat Weight": 1.0, "Coat Roughness": 0.02})
cream = plastic("cream", rgb("e6dcc2"), 0.5)
purple = plastic("purple", rgb("5b3f8a"), 0.45)
red_btn = plastic("red", rgb("b3242a"), 0.4)
maroon = plastic("maroon", rgb("8a1d4a"), 0.4)
turquoise = plastic("turquoise", rgb("2a9eae"), 0.42, **{"Coat Weight": 0.5})
gb_screen = plastic("gb screen", rgb("8b9a3c"), 0.35)
smoke = mat("smoked window", **{"Base Color": rgb("1a1c22"), "Roughness": 0.05, "Transmission Weight": 0.6, "IOR": 1.45})
clear = mat("clear plastic", **{"Base Color": rgb("ffffff"), "Roughness": 0.05, "Transmission Weight": 1.0, "IOR": 1.45})
cup_m = mat("cup", **{"Base Color": rgb("dfe3ea"), "Roughness": 0.25, "Transmission Weight": 0.85, "IOR": 1.4})
fur = mat("plush", **{"Base Color": rgb("eeeeea"), "Roughness": 1.0, "Sheen Weight": 1.0, "Sheen Roughness": 0.6})
beak = plastic("beak", rgb("e7a35a"), 0.8)
rubber = plastic("rubber", rgb("1d1d1d"), 0.9)
green_glow = emit("green glow", rgb("4cff6a"), 4.0)
red_glow = emit("red led", rgb("ff2a2a"), 12.0)
marquee = emit("marquee", rgb("ffb347"), 3.0)
def lava_mat():   # dark purple liquid with glowing red-pink wax in it
    m = mat("lava", **{"Roughness": 0.35}); nt = m.node_tree; p = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    nz = nt.nodes.new("ShaderNodeTexNoise"); nz.inputs["Scale"].default_value = 9; nz.inputs["Detail"].default_value = 2
    nt.links.new(tc.outputs["Object"], nz.inputs["Vector"])
    r = nt.nodes.new("ShaderNodeValToRGB"); cr = r.color_ramp
    cr.elements[0].position, cr.elements[0].color = 0.55, rgb("2a0b45")
    cr.elements[1].position, cr.elements[1].color = 0.62, rgb("ff3b6b")
    nt.links.new(nz.outputs["Fac"], r.inputs["Fac"])
    nt.links.new(r.outputs["Color"], p.inputs["Base Color"]); nt.links.new(r.outputs["Color"], p.inputs["Emission Color"])
    p.inputs["Emission Strength"].default_value = 1.6
    return m
lava_glass = lava_mat()
lava_blob = emit("lava blob", rgb("ff3b5c"), 2.5)
record_m = mat("record", **{"Base Color": rgb("0a0a0a"), "Roughness": 0.18, "Coat Weight": 0.6})
cd_m = mat("cd", **{"Base Color": rgb("d8d8e0"), "Metallic": 1.0, "Roughness": 0.12, "Anisotropic": 0.8})

def label_mat(name, a, b):
    """a disc label with a half-and-half split and a stripe, so its turning reads"""
    m = mat(name, Roughness=0.6); nt = m.node_tree; p = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ"); nt.links.new(tc.outputs["Object"], sep.inputs[0])
    gt = nt.nodes.new("ShaderNodeMath"); gt.operation = 'GREATER_THAN'; gt.inputs[1].default_value = 0.0
    nt.links.new(sep.outputs[0], gt.inputs[0])
    mx = nt.nodes.new("ShaderNodeMix"); mx.data_type = 'RGBA'
    mx.inputs[6].default_value = a; mx.inputs[7].default_value = b
    nt.links.new(gt.outputs[0], mx.inputs[0]); nt.links.new(mx.outputs[2], p.inputs["Base Color"])
    return m

# ------------------------------------------------------------------ shapes
def put(o, m):
    o.data.materials.clear(); o.data.materials.append(m); return o

COLL = {}
def coll(name):
    if name not in COLL:
        c = bpy.data.collections.new(name); sc.collection.children.link(c); COLL[name] = c
    return COLL[name]
CUR = ["room"]
def own(o):
    for c in list(o.users_collection): c.objects.unlink(o)
    coll(CUR[0]).objects.link(o); return o

def box(name, size, loc, m, bevel=0.0, rot=(0, 0, 0), seg=3):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc, rotation=rot)
    o = bpy.context.object; o.name = name; o.scale = size
    bpy.ops.object.transform_apply(scale=True)
    if bevel > 0:
        b = o.modifiers.new("bevel", "BEVEL"); b.width = bevel; b.segments = seg; b.harden_normals = True
        bpy.ops.object.shade_smooth()
    return own(put(o, m))

def cyl(name, r, depth, loc, m, rot=(0, 0, 0), verts=48, bevel=0.0):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=depth, location=loc, rotation=rot)
    o = bpy.context.object; o.name = name
    if bevel > 0:
        b = o.modifiers.new("bevel", "BEVEL"); b.width = bevel; b.segments = 3; b.harden_normals = True
    bpy.ops.object.shade_smooth()
    return own(put(o, m))

def sphere(name, r, loc, m, scale=(1, 1, 1)):
    bpy.ops.mesh.primitive_uv_sphere_add(radius=r, location=loc, segments=32, ring_count=16)
    o = bpy.context.object; o.name = name; o.scale = scale; bpy.ops.object.shade_smooth(); return own(put(o, m))

def cone(name, r1, r2, depth, loc, m, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cone_add(vertices=48, radius1=r1, radius2=r2, depth=depth, location=loc, rotation=rot)
    o = bpy.context.object; o.name = name; bpy.ops.object.shade_smooth(); return own(put(o, m))

def torus(name, R, r, loc, rot, m):
    bpy.ops.mesh.primitive_torus_add(major_radius=R, minor_radius=r, major_segments=64, minor_segments=16, location=loc, rotation=rot)
    o = bpy.context.object; o.name = name; bpy.ops.object.shade_smooth(); return own(put(o, m))

def rod(name, a, b, r, m):
    a, b = Vector(a), Vector(b); d = b - a
    o = cyl(name, r, d.length, (a + b) / 2, m, verts=16)
    o.rotation_mode = 'QUATERNION'; o.rotation_quaternion = Vector((0, 0, 1)).rotation_difference(d.normalized())
    return o

def profile(name, pts, x0, x1, m, bevel=0.0):
    """a shape drawn side-on (y, z pairs) and pushed out from x0 to x1"""
    me = bpy.data.meshes.new(name); bm = bmesh.new()
    left = [bm.verts.new((x0, y, z)) for y, z in pts]; right = [bm.verts.new((x1, y, z)) for y, z in pts]
    bm.faces.new(left[::-1]); bm.faces.new(right)
    n = len(pts)
    for i in range(n):
        j = (i + 1) % n; bm.faces.new((left[i], left[j], right[j], right[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); sc.collection.objects.link(o)
    if bevel > 0:
        b = o.modifiers.new("bevel", "BEVEL"); b.width = bevel; b.segments = 3; b.harden_normals = True
    return own(put(o, m))

# ------------------------------------------------------------------ the room
CUR[0] = "room"
box("rug", (4.6, 4.4, 0.02), (0, -0.9, -0.01), rug)
box("floor", (8, 8, 0.01), (0, 0, -0.03), walnut_dark)
box("back wall", (6, 0.05, 3.2), (0, 1.05, 1.6), wall)
for s in (-1, 1):
    box(f"side wall {s}", (0.05, 5, 3.2), (s * 2.25, -1.4, 1.6), wall)
# the black curtain, folded
me = bpy.data.meshes.new("curtain"); bm = bmesh.new()
NX, NZ = 160, 2; XS = [-1.0 + 2.0 * i / NX for i in range(NX + 1)]
rows = []
for k in range(NZ + 1):
    z = 2.9 * k / NZ
    rows.append([bm.verts.new((x, 0.93 + 0.035 * math.sin(x * 23) + 0.015 * math.sin(x * 61 + 1.3), z)) for x in XS])
for k in range(NZ):
    for i in range(NX):
        bm.faces.new((rows[k][i], rows[k][i + 1], rows[k + 1][i + 1], rows[k + 1][i]))
bm.to_mesh(me); bm.free()
cur = bpy.data.objects.new("curtain", me); sc.collection.objects.link(cur); own(put(cur, velvet))
for p in cur.data.polygons: p.use_smooth = True
# the painted records on the left of the wall and the poster on the right (made-up patterns)
disc_a = ramp_mat("painted record a", [(0.0, rgb("ff5fa2")), (0.25, rgb("ffd23f")), (0.5, rgb("6ad1ff")), (0.75, rgb("9b5de5")), (1.0, rgb("ff8a3d"))], tex="magic", scale=7.0, rough=0.5)
disc_b = ramp_mat("painted record b", [(0.0, rgb("111111")), (0.3, rgb("f7d046")), (0.55, rgb("f26ca7")), (0.8, rgb("5ec8e5")), (1.0, rgb("111111"))], tex="voronoi", scale=18.0, rough=0.5)
for k, (z, m) in enumerate(((1.5, disc_a), (1.1, disc_b))):
    cyl(f"painted record {k}", 0.17, 0.006, (-1.15, 1.02, z), m, rot=(math.pi / 2, 0, 0), verts=96)
    cyl(f"painted record label {k}", 0.05, 0.008, (-1.15, 1.02, z), plastic(f"label {k}", rgb("f4e9b0") if k else rgb("ff7ab8"), 0.5), rot=(math.pi / 2, 0, 0))
poster = ramp_mat("poster", [(0.0, rgb("ff7a1a")), (0.45, rgb("ff9a3c")), (0.55, rgb("2f8f4e")), (0.62, rgb("111111")), (0.7, rgb("ff8f2e")), (1.0, rgb("ffb35c"))], tex="noise", scale=5.0, rough=0.8)
box("poster", (0.62, 0.006, 0.8), (1.3, 1.02, 1.32), poster)
box("outlet", (0.07, 0.01, 0.11), (1.08, 1.02, 0.72), plastic("outlet", rgb("efe9dc"), 0.4))

# the stand: walnut, an open shelf on the left, two cane drawers
SX0, SX1, SY0, SY1 = -0.9, 0.9, 0.0, 0.42
box("stand top", (SX1 - SX0, SY1 - SY0, 0.035), (0, 0.21, TOP - 0.0175), walnut, bevel=0.012)
box("stand bottom", (SX1 - SX0 - 0.04, SY1 - SY0, 0.03), (0, 0.21, 0.17), walnut, bevel=0.01)
for s in (-1, 1):
    box(f"stand side {s}", (0.035, SY1 - SY0, TOP - 0.17), (s * (SX1 - 0.0175), 0.21, (TOP + 0.17) / 2), walnut, bevel=0.012)
box("stand back", (SX1 - SX0 - 0.04, 0.02, TOP - 0.2), (0, SY1 - 0.01, (TOP + 0.17) / 2), walnut_dark)
box("stand divider", (0.025, SY1 - SY0 - 0.02, TOP - 0.2), (-0.3, 0.21, (TOP + 0.17) / 2), walnut)
for k, (x0, x1) in enumerate(((-0.29, 0.29), (0.31, 0.88))):
    cx = (x0 + x1) / 2; wdt = x1 - x0 - 0.015
    box(f"drawer frame {k}", (wdt, 0.025, TOP - 0.215), (cx, -0.005, (TOP + 0.17) / 2), walnut, bevel=0.01)
    box(f"drawer cane {k}", (wdt - 0.05, 0.02, TOP - 0.265), (cx, -0.012, (TOP + 0.17) / 2), cane)
for sx in (-1, 1):
    for sy in (0.06, 0.36):
        rod(f"leg {sx} {sy}", (sx * 0.78, sy, 0.17), (sx * 0.84, sy + (-0.03 if sy < 0.2 else 0.03), 0.0), 0.018, walnut)
for k in range(9):   # the little tiles on the open shelf
    box(f"tile {k}", (0.04, 0.028, 0.012), (-0.85 + random.random() * 0.45, 0.05 + random.random() * 0.3, 0.192), cream, bevel=0.003, rot=(0, 0, random.random() * 3))
# the checkered cloth on the right of the top, hanging over the front edge
box("cloth top", (0.62, SY1 - SY0 + 0.01, 0.004), (0.6, 0.205, TOP + 0.002), cloth)
box("cloth front", (0.62, 0.004, 0.09), (0.6, -0.004, TOP - 0.043), cloth)
# the game cases between the console and the TV, spines out
for k in range(7):
    spine = [black, black, plastic("case blue", rgb("2b5fae"), 0.35), black, cream, cream, black][k]
    box(f"case {k}", (0.015, 0.135, 0.19), (-0.445 + k * 0.0152, 0.17, TOP + 0.095), spine, bevel=0.002)
# the lava lamp at the back right
LX, LY = 0.84, 0.36
cone("lava base", 0.07, 0.04, 0.16, (LX, LY, TOP + 0.08), silver)
cone("lava glass", 0.04, 0.065, 0.3, (LX, LY, TOP + 0.31), lava_glass)
cone("lava cap", 0.04, 0.003, 0.15, (LX, LY, TOP + 0.535), silver)
cyl("cup", 0.042, 0.13, (-0.84, 0.25, TOP + 0.065), cup_m)

# ------------------------------------------------------------------ the TVs (centre of the stand)
TVS = ["bw", "wood", "arcade", "crt", "flat", "laptop", "phone", "radio"]
SCREENS = {}
def screen(key, corners):
    SCREENS[key] = [Vector(c) for c in corners]

def tv_bw():   # 1950s portable, cream, rabbit ears
    y = 0.22
    box("bw case", (0.42, 0.32, 0.34), (0, y, TOP + 0.19), cream, bevel=0.05, seg=5)
    box("bw feet", (0.36, 0.26, 0.02), (0, y, TOP + 0.01), rubber, bevel=0.005)
    box("bw bezel", (0.29, 0.02, 0.25), (-0.045, y - 0.16, TOP + 0.2), plastic("bw bezel", rgb("b8ad93"), 0.5), bevel=0.03, seg=5)
    box("bw screen", (0.25, 0.012, 0.21), (-0.045, y - 0.168, TOP + 0.2), glass_dark, bevel=0.035, seg=5)
    screen("bw", [(-0.165, y - 0.176, TOP + 0.295), (0.075, y - 0.176, TOP + 0.295), (0.075, y - 0.176, TOP + 0.105), (-0.165, y - 0.176, TOP + 0.105)])
    for k in range(6):
        box(f"bw grille {k}", (0.06, 0.006, 0.008), (0.155, y - 0.163, TOP + 0.26 - k * 0.022), grey_d)
    for k, z in enumerate((0.13, 0.085)):
        cyl(f"bw knob {k}", 0.018, 0.02, (0.155, y - 0.172, TOP + z), plastic("bakelite", rgb("3a2a1e"), 0.3), rot=(math.pi / 2, 0, 0))
    torus("bw handle", 0.09, 0.008, (0, y, TOP + 0.36), (0, math.pi / 2, 0), silver)
    for s in (-1, 1):
        rod(f"bw antenna {s}", (s * 0.02, y + 0.06, TOP + 0.36), (s * 0.22, y + 0.12, TOP + 0.72), 0.003, chrome)
        sphere(f"bw antenna tip {s}", 0.006, (s * 0.22, y + 0.12, TOP + 0.72), chrome)

def tv_wood():   # 1970s wood-grain table TV, screen left, dials right
    y = 0.22
    box("wood case", (0.64, 0.42, 0.46), (0, y, TOP + 0.235), walnut, bevel=0.02)
    box("wood face", (0.6, 0.012, 0.42), (0, y - 0.212, TOP + 0.235), plastic("wood face", rgb("2b2522"), 0.5), bevel=0.006)
    box("wood bezel", (0.43, 0.014, 0.35), (-0.075, y - 0.218, TOP + 0.24), silver, bevel=0.03)
    box("wood screen", (0.39, 0.012, 0.31), (-0.075, y - 0.223, TOP + 0.24), glass_dark, bevel=0.045, seg=5)
    screen("wood", [(-0.255, y - 0.23, TOP + 0.38), (0.105, y - 0.23, TOP + 0.38), (0.105, y - 0.23, TOP + 0.1), (-0.255, y - 0.23, TOP + 0.1)])
    for k, z in enumerate((0.36, 0.27)):
        cyl(f"wood dial {k}", 0.032, 0.03, (0.215, y - 0.225, TOP + z), silver, rot=(math.pi / 2, 0, 0), bevel=0.004)
        box(f"wood dial mark {k}", (0.004, 0.004, 0.025), (0.215, y - 0.242, TOP + z + 0.012), black)
    box("wood speaker", (0.11, 0.008, 0.14), (0.215, y - 0.218, TOP + 0.115), ramp_mat("speaker cloth", [(0, rgb("6a5642")), (1, rgb("4a3b2c"))], tex="noise", scale=300.0, rough=1.0))
    for s in (-1, 1):
        cone(f"wood leg {s}", 0.012, 0.008, 0.02, (s * 0.27, y, TOP + 0.002), silver)

def tv_arcade():   # a bartop arcade cabinet
    x0, x1 = -0.23, 0.23
    side = plastic("arcade side", rgb("6b2bd9"), 0.35)
    pts = [(-0.22, 0.0), (-0.22, 0.13), (-0.28, 0.17), (-0.13, 0.215), (-0.07, 0.47), (-0.11, 0.49), (-0.11, 0.6), (0.24, 0.6), (0.24, 0.0)]
    pts = [(y + 0.25, z + TOP) for y, z in pts]
    profile("arcade side l", pts, x0, x0 + 0.02, side, bevel=0.004)
    profile("arcade side r", pts, x1 - 0.02, x1, side, bevel=0.004)
    inner = [(y + 0.25, z + TOP) for y, z in [(-0.215, 0.002), (-0.215, 0.13), (-0.27, 0.165), (-0.125, 0.21), (-0.065, 0.465), (-0.105, 0.485), (-0.105, 0.595), (0.235, 0.595), (0.235, 0.002)]]
    profile("arcade body", inner, x0 + 0.02, x1 - 0.02, black)
    a = Vector((0, -0.13 + 0.25, TOP + 0.215 + 0.03)); b = Vector((0, -0.07 + 0.25, TOP + 0.47 - 0.025))
    ang = math.atan2(b.y - a.y, b.z - a.z)
    mid = (a + b) / 2; ln = (b - a).length
    box("arcade screen", (0.36, 0.006, ln), mid + Vector((0, -0.008, 0)), glass_dark, rot=(-ang, 0, 0), bevel=0.01)
    n = Vector((0, -math.cos(ang), math.sin(ang))) * 0.012
    screen("arcade", [Vector((-0.17, a.y, a.z)) + (b - a) * 1.0 + n, Vector((0.17, a.y, a.z)) + (b - a) * 1.0 + n,
                      Vector((0.17, a.y, a.z)) + n, Vector((-0.17, a.y, a.z)) + n])
    box("arcade marquee", (0.42, 0.01, 0.09), (0, -0.11 + 0.25 - 0.006, TOP + 0.545), marquee, rot=(0, 0, 0))
    cp = Vector((0, (-0.28 - 0.13) / 2 + 0.25, TOP + (0.17 + 0.215) / 2))
    cpa = math.atan2(0.045, 0.15)
    box("arcade panel", (0.42, 0.155, 0.006), cp + Vector((0, 0, 0.004)), plastic("panel", rgb("1b1b1b"), 0.4), rot=(cpa, 0, 0))
    rod("arcade stick", cp + Vector((-0.1, 0, 0.005)), cp + Vector((-0.1, 0, 0.07)), 0.005, chrome)
    sphere("arcade ball", 0.016, cp + Vector((-0.1, 0, 0.075)), red_btn)
    for k in range(3):
        cyl(f"arcade button {k}", 0.012, 0.012, cp + Vector((0.02 + k * 0.045, -0.01 + 0.012 * k, 0.012 + 0.004 * k)), [red_btn, plastic("btn y", rgb("f2c52b"), 0.4), plastic("btn b", rgb("2b6cf2"), 0.4)][k], rot=(cpa, 0, 0))
    box("arcade kick", (0.42, 0.006, 0.12), (0, 0.032, TOP + 0.07), plastic("kick", rgb("222222"), 0.5))
    box("arcade coin", (0.05, 0.008, 0.035), (0, 0.027, TOP + 0.08), red_glow)

def tv_crt():   # his black tube TV, the checkered cloth on top and the white plush duck
    y = 0.22
    box("crt front", (0.54, 0.06, 0.45), (0, y - 0.19, TOP + 0.225), black, bevel=0.03)
    box("crt body", (0.5, 0.3, 0.42), (0, y - 0.03, TOP + 0.21), black, bevel=0.04)
    box("crt back", (0.36, 0.2, 0.3), (0, y + 0.15, TOP + 0.19), black, bevel=0.05)
    box("crt glass", (0.45, 0.02, 0.33), (0, y - 0.22, TOP + 0.255), glass_dark, bevel=0.05, seg=6)
    screen("crt", [(-0.215, y - 0.232, TOP + 0.41), (0.215, y - 0.232, TOP + 0.41), (0.215, y - 0.232, TOP + 0.1), (-0.215, y - 0.232, TOP + 0.1)])
    box("crt strip", (0.5, 0.004, 0.035), (0, y - 0.221, TOP + 0.045), charcoal)
    for k in range(4):
        box(f"crt button {k}", (0.02, 0.006, 0.01), (0.12 + k * 0.03, y - 0.224, TOP + 0.045), grey_d)
    box("crt cloth top", (0.56, 0.4, 0.006), (0, y - 0.02, TOP + 0.453), cloth, bevel=0.002)
    box("crt cloth hang", (0.56, 0.006, 0.05), (0, y - 0.222, TOP + 0.43), cloth)
    sphere("duck body", 0.06, (0.03, y + 0.02, TOP + 0.51), fur, scale=(1.2, 1, 0.85))
    sphere("duck head", 0.045, (0.0, y - 0.03, TOP + 0.57), fur)
    sphere("duck beak", 0.022, (-0.005, y - 0.075, TOP + 0.56), beak, scale=(1.3, 1, 0.55))
    for s in (-1, 1):
        sphere(f"duck eye {s}", 0.006, (s * 0.018 - 0.002, y - 0.068, TOP + 0.585), black)

def tv_flat():   # a flat screen on its foot
    y = 0.2
    box("flat foot", (0.3, 0.2, 0.012), (0, y, TOP + 0.006), black, bevel=0.004)
    box("flat neck", (0.06, 0.03, 0.08), (0, y + 0.02, TOP + 0.05), black)
    box("flat panel", (0.74, 0.04, 0.43), (0, y, TOP + 0.08 + 0.215), black, bevel=0.006)
    box("flat glass", (0.72, 0.004, 0.41), (0, y - 0.021, TOP + 0.08 + 0.215), glass_dark)
    screen("flat", [(-0.36, y - 0.024, TOP + 0.5), (0.36, y - 0.024, TOP + 0.5), (0.36, y - 0.024, TOP + 0.09), (-0.36, y - 0.024, TOP + 0.09)])

def tv_laptop():   # an open laptop
    y = 0.16
    box("laptop base", (0.34, 0.24, 0.016), (0, y, TOP + 0.008), silver, bevel=0.006)
    box("laptop keys", (0.29, 0.11, 0.002), (0, y + 0.03, TOP + 0.017), black_matte)
    box("laptop pad", (0.1, 0.065, 0.001), (0, y - 0.065, TOP + 0.0165), plastic("pad", rgb("a9a9ad"), 0.3))
    ang = math.radians(16)
    hinge = Vector((0, y + 0.12, TOP + 0.016))
    up = Vector((0, math.sin(ang), math.cos(ang))); fwd = Vector((0, -math.cos(ang), math.sin(ang)))
    box("laptop lid", (0.34, 0.008, 0.23), hinge + up * 0.115 - fwd * 0.004, silver, rot=(-ang, 0, 0), bevel=0.004)
    box("laptop glass", (0.33, 0.002, 0.22), hinge + up * 0.115 + fwd * 0.001, glass_dark, rot=(-ang, 0, 0))
    o = hinge + fwd * 0.003
    screen("laptop", [o + up * 0.215 - Vector((0.155, 0, 0)), o + up * 0.215 + Vector((0.155, 0, 0)), o + up * 0.022 + Vector((0.155, 0, 0)), o + up * 0.022 - Vector((0.155, 0, 0))])

# 6 and 7 (his ask 2026-11-23): the speakers FL Studio's "Old Telephone" and "Radio" EQ presets sound like.
# No screen on either: the phone's "screen" is its dial's centre card, the radio's is its tuning dial (the window lights it).
def tv_phone():   # a black rotary desk telephone, the handset on its cradle, a curly cord
    y = 0.2
    bake = plastic("bakelite black", rgb("141414"), 0.22)
    pts = [(-0.13, 0.0), (0.11, 0.0), (0.11, 0.07), (0.07, 0.10), (-0.02, 0.105), (-0.13, 0.03)]
    profile("phone body", [(py + y, pz + TOP) for py, pz in pts], -0.14, 0.14, bake, bevel=0.012)
    box("phone foot", (0.27, 0.23, 0.008), (0, y - 0.01, TOP + 0.004), rubber, bevel=0.003)
    # the dial on the sloped front: a frame u (across), v (up the slope), n (out of it)
    a, b = Vector((0, y - 0.13, TOP + 0.03)), Vector((0, y - 0.02, TOP + 0.105))
    v = (b - a).normalized(); n = Vector((0, -v.z, v.y)); u = Vector((1, 0, 0))
    rx = math.atan2(-n.y, n.z)
    c = (a + b) / 2 + n * 0.002
    def at(du, dv, dn): return c + u * du + v * dv + n * dn
    cyl("phone dial plate", 0.056, 0.006, at(0, 0, 0.003), plastic("dial card", rgb("f1ece0"), 0.5), rot=(rx, 0, 0))
    torus("phone dial rim", 0.056, 0.004, at(0, 0, 0.007), (rx, 0, 0), chrome)
    for k in range(10):   # the finger holes, round the wheel from the stop
        ang = math.radians(60 + k * 27)
        cyl(f"phone hole {k}", 0.0085, 0.004, at(0.037 * math.cos(ang), 0.037 * math.sin(ang), 0.0045), plastic("hole", rgb("080808"), 0.95), rot=(rx, 0, 0), verts=24)
    cyl("phone dial centre", 0.018, 0.004, at(0, 0, 0.009), plastic("centre card", rgb("fbf7ea"), 0.5), rot=(rx, 0, 0))
    box("phone finger stop", (0.006, 0.02, 0.006), at(0.045, -0.032, 0.01), chrome, rot=(rx, 0, math.radians(35)))
    s = 0.012
    screen("phone", [at(-s, s, 0.012), at(s, s, 0.012), at(s, -s, 0.012), at(-s, -s, 0.012)])
    # the cradle and the handset across the top
    for sx in (-1, 1):
        box(f"phone cradle {sx}", (0.03, 0.03, 0.03), (sx * 0.085, y + 0.03, TOP + 0.115), bake, bevel=0.008)
    hz = TOP + 0.15
    box("phone handle", (0.2, 0.042, 0.032), (0, y + 0.03, hz + 0.008), bake, bevel=0.014, seg=4)
    for sx in (-1, 1):
        cyl(f"phone cup {sx}", 0.04, 0.045, (sx * 0.115, y + 0.03, hz - 0.004), bake, bevel=0.012)
        cyl(f"phone cup cap {sx}", 0.04, 0.004, (sx * 0.115, y + 0.03, hz - 0.028), bake)   # closed underneath (rule: shapes read solid)
    # the curly cord: from the handset's left end down to the body's left side
    p0, p1 = Vector((-0.15, y + 0.03, hz - 0.02)), Vector((-0.15, y + 0.07, TOP + 0.03))
    for k in range(16):
        t = k / 15; p = p0.lerp(p1, t) + Vector((-0.035 * math.sin(math.pi * t), 0, 0))
        torus(f"phone cord {k}", 0.008, 0.0025, p, (0, math.pi / 2, 0), bake)

def tv_radio():   # a 1950s wood table radio: cloth grille left, the cream tuning dial right, two knobs
    y = 0.2
    box("radio case", (0.5, 0.22, 0.28), (0, y, TOP + 0.14), walnut, bevel=0.04, seg=5)
    ivory = plastic("radio ivory", rgb("e9dfc4"), 0.4)
    box("radio front", (0.45, 0.01, 0.23), (0, y - 0.111, TOP + 0.14), ivory, bevel=0.012, seg=4)
    box("radio grille", (0.2, 0.006, 0.17), (-0.105, y - 0.117, TOP + 0.15),
        ramp_mat("radio cloth", [(0, rgb("8a6a45")), (1, rgb("5e4630"))], tex="noise", scale=320.0, rough=1.0))
    for k in range(5):
        box(f"radio bar {k}", (0.205, 0.006, 0.006), (-0.105, y - 0.122, TOP + 0.08 + k * 0.035), plastic("brass", rgb("b08d4a"), 0.3, Metallic=0.9))
    box("radio dial", (0.17, 0.006, 0.085), (0.11, y - 0.117, TOP + 0.185), plastic("dial face", rgb("f4e6bf"), 0.45))
    for k in range(9):
        box(f"radio tick {k}", (0.003, 0.004, 0.022 if k % 2 == 0 else 0.012), (0.04 + k * 0.0175, y - 0.12, TOP + 0.2), plastic("tick", rgb("3b2a1a"), 0.6))
    box("radio dial glass", (0.174, 0.004, 0.089), (0.11, y - 0.121, TOP + 0.185), mat("dial glass", **{"Base Color": rgb("ffffff"), "Roughness": 0.05, "Transmission Weight": 1.0, "IOR": 1.45}))
    screen("radio", [(0.025, y - 0.124, TOP + 0.2275), (0.195, y - 0.124, TOP + 0.2275), (0.195, y - 0.124, TOP + 0.1425), (0.025, y - 0.124, TOP + 0.1425)])
    knob = plastic("radio knob", rgb("4a2f1c"), 0.3)
    for k, x in enumerate((0.065, 0.155)):
        cyl(f"radio knob {k}", 0.024, 0.025, (x, y - 0.125, TOP + 0.08), knob, rot=(math.pi / 2, 0, 0), bevel=0.004)
        box(f"radio knob mark {k}", (0.003, 0.004, 0.016), (x, y - 0.139, TOP + 0.088), ivory)
    for sx in (-1, 1):
        box(f"radio foot {sx}", (0.06, 0.18, 0.012), (sx * 0.19, y, TOP + 0.002), rubber, bevel=0.004)

# ------------------------------------------------------------------ the consoles (left of the TV)
CONSOLES = ["nes", "gameboy", "snes", "ps1", "n64", "gamecube", "xbox", "seriesx"]
CX, CY = -0.64, 0.2
LEDS = {}
def led(key, p, m=red_glow, r=0.004):
    sphere(f"{key} led", r, p, m); LEDS.setdefault(key, []).append(Vector(p))

def c_nes():
    box("nes lower", (0.256, 0.2, 0.04), (CX, CY, TOP + 0.02), grey_d, bevel=0.003)
    box("nes upper", (0.256, 0.2, 0.045), (CX, CY, TOP + 0.0625), grey_l, bevel=0.003)
    box("nes door", (0.15, 0.004, 0.032), (CX - 0.035, CY - 0.1, TOP + 0.064), grey_l, bevel=0.002)
    box("nes strip", (0.256, 0.004, 0.016), (CX, CY - 0.1, TOP + 0.035), black)
    for k, x in enumerate((-0.09, -0.05)):
        box(f"nes btn {k}", (0.03, 0.006, 0.01), (CX + x, CY - 0.102, TOP + 0.035), grey_m)
    led("nes", (CX - 0.115, CY - 0.103, TOP + 0.035))
    for k, x in enumerate((0.06, 0.1)):
        box(f"nes port {k}", (0.02, 0.006, 0.012), (CX + x, CY - 0.102, TOP + 0.012), black)
    for k in range(8):
        box(f"nes rib {k}", (0.1, 0.004, 0.003), (CX + 0.06, CY - 0.06 + k * 0.012, TOP + 0.086), grey_d)

def c_gameboy():
    ang = math.radians(14)
    rot = (-ang, 0, 0)
    base = Vector((CX + 0.02, CY - 0.02, TOP))
    up = Vector((0, math.sin(ang), math.cos(ang))); fwd = Vector((0, -math.cos(ang), math.sin(ang)))
    c = base + up * 0.074
    box("gb body", (0.09, 0.032, 0.148), c, grey_l, rot=rot, bevel=0.006)
    box("gb bezel", (0.076, 0.004, 0.064), c + up * 0.032 - fwd * -0.017, plastic("gb bezel", rgb("50505a"), 0.4), rot=rot, bevel=0.004)
    box("gb screen", (0.047, 0.004, 0.043), c + up * 0.032 - fwd * -0.0185, gb_screen, rot=rot)
    led("gameboy", c + up * 0.04 + Vector((-0.031, 0, 0)) - fwd * -0.02, r=0.002)
    box("gb pad h", (0.022, 0.006, 0.007), c - up * 0.022 + Vector((-0.022, 0, 0)) - fwd * -0.017, black, rot=rot)
    box("gb pad v", (0.007, 0.006, 0.022), c - up * 0.022 + Vector((-0.022, 0, 0)) - fwd * -0.017, black, rot=rot)
    for k, (dx, dz) in enumerate(((0.016, -0.026), (0.03, -0.018))):
        cyl(f"gb btn {k}", 0.0055, 0.005, c + up * dz + Vector((dx, 0, 0)) - fwd * -0.017, maroon, rot=(math.pi / 2 - ang, 0, 0))
    box("gb stand", (0.07, 0.05, 0.01), (CX + 0.02, CY + 0.0, TOP + 0.005), clear)

def c_snes():
    box("snes body", (0.24, 0.2, 0.05), (CX, CY, TOP + 0.025), grey_l, bevel=0.012)
    box("snes top", (0.2, 0.16, 0.022), (CX, CY + 0.01, TOP + 0.06), grey_m, bevel=0.01)
    box("snes cart", (0.11, 0.022, 0.07), (CX, CY + 0.01, TOP + 0.09), grey_m, bevel=0.006)
    box("snes label", (0.08, 0.002, 0.04), (CX, CY - 0.002, TOP + 0.1), cream)
    for k, x in enumerate((-0.075, 0.075)):
        box(f"snes slider {k}", (0.03, 0.03, 0.012), (CX + x, CY - 0.05, TOP + 0.07), purple, bevel=0.004)
    box("snes eject", (0.04, 0.02, 0.012), (CX, CY - 0.055, TOP + 0.064), purple, bevel=0.004)
    led("snes", (CX - 0.105, CY - 0.1, TOP + 0.035))
    for k, x in enumerate((-0.035, 0.035)):
        box(f"snes port {k}", (0.03, 0.006, 0.014), (CX + x, CY - 0.101, TOP + 0.02), grey_d)

def c_ps1():
    box("ps1 body", (0.27, 0.19, 0.055), (CX, CY, TOP + 0.0275), grey_l, bevel=0.01)
    cyl("ps1 lid", 0.075, 0.008, (CX - 0.03, CY + 0.01, TOP + 0.058), grey_l, bevel=0.003)
    cyl("ps1 lid ring", 0.077, 0.004, (CX - 0.03, CY + 0.01, TOP + 0.0555), grey_m)
    for k, (dx, dy) in enumerate(((0.09, 0.04), (0.09, -0.04), (0.105, 0.0))):
        cyl(f"ps1 btn {k}", 0.009, 0.006, (CX + dx, CY + dy, TOP + 0.057), grey_m)
    led("ps1", (CX + 0.075, CY - 0.06, TOP + 0.056), m=emit("ps1 led", rgb("4cff6a"), 10.0), r=0.003)
    for k, x in enumerate((-0.04, 0.04)):
        box(f"ps1 port {k}", (0.035, 0.006, 0.014), (CX + x, CY - 0.096, TOP + 0.022), grey_d)

def c_n64():
    box("n64 body", (0.26, 0.19, 0.045), (CX, CY, TOP + 0.0225), charcoal, bevel=0.012)
    box("n64 hump", (0.2, 0.13, 0.03), (CX, CY + 0.015, TOP + 0.055), charcoal, bevel=0.014)
    box("n64 cart", (0.1, 0.02, 0.065), (CX, CY + 0.02, TOP + 0.09), grey_m, bevel=0.006)
    box("n64 label", (0.075, 0.002, 0.035), (CX, CY + 0.009, TOP + 0.1), plastic("n64 label", rgb("d9452b"), 0.5))
    for k, x in enumerate((-0.06, 0.06)):
        box(f"n64 slider {k}", (0.03, 0.022, 0.012), (CX + x, CY - 0.045, TOP + 0.07), grey_d, bevel=0.003)
    led("n64", (CX - 0.11, CY - 0.096, TOP + 0.03))
    for k in range(4):
        box(f"n64 port {k}", (0.025, 0.006, 0.012), (CX - 0.06 + k * 0.04, CY - 0.096, TOP + 0.016), black)

def c_gamecube():
    x, y = CX + 0.04, CY
    box("gc body", (0.15, 0.16, 0.11), (x, y, TOP + 0.055), black, bevel=0.008)
    box("gc front", (0.152, 0.008, 0.05), (x, y - 0.08, TOP + 0.027), silver, bevel=0.003)
    cyl("gc lid", 0.06, 0.004, (x, y + 0.005, TOP + 0.112), charcoal, bevel=0.002)
    for k in range(4):
        cyl(f"gc port {k}", 0.009, 0.004, (x - 0.054 + k * 0.036, y - 0.085, TOP + 0.027), black, rot=(math.pi / 2, 0, 0))
    torus("gc handle", 0.05, 0.007, (x, y + 0.085, TOP + 0.095), (math.pi / 2, 0, 0), black)
    box("gc button", (0.03, 0.006, 0.012), (x - 0.04, y - 0.081, TOP + 0.075), charcoal)
    led("gamecube", (x + 0.05, y - 0.083, TOP + 0.075), m=emit("gc led", rgb("4cff6a"), 10.0), r=0.003)

def c_xbox():
    x = CX + 0.02
    box("xbox body", (0.3, 0.25, 0.09), (x, CY + 0.02, TOP + 0.045), black, bevel=0.025)
    cyl("xbox jewel ring", 0.045, 0.01, (x, CY + 0.02, TOP + 0.09), black, bevel=0.003)
    cyl("xbox jewel", 0.034, 0.012, (x, CY + 0.02, TOP + 0.091), green_glow)
    box("xbox tray", (0.16, 0.004, 0.012), (x, CY - 0.105, TOP + 0.06), charcoal)
    for k in range(4):
        box(f"xbox port {k}", (0.025, 0.006, 0.014), (x - 0.09 + k * 0.06, CY - 0.104, TOP + 0.022), charcoal)
    torus("xbox power ring", 0.009, 0.0025, (x + 0.11, CY - 0.106, TOP + 0.06), (math.pi / 2, 0, 0), green_glow)
    LEDS.setdefault("xbox", []).append(Vector((x + 0.11, CY - 0.108, TOP + 0.06)))

def c_seriesx():
    x = CX + 0.03
    box("sx body", (0.151, 0.151, 0.301), (x, CY + 0.02, TOP + 0.1505), black_matte, bevel=0.006)
    box("sx top", (0.14, 0.14, 0.004), (x, CY + 0.02, TOP + 0.3), emit("sx vent", rgb("1f5a2a"), 0.6))
    for i in range(9):
        for j in range(9):
            if math.hypot(i - 4, j - 4) < 4.7:
                cyl(f"sx hole {i} {j}", 0.0055, 0.006, (x - 0.06 + i * 0.015, CY + 0.02 - 0.06 + j * 0.015, TOP + 0.301), black_matte, verts=12)
    box("sx slot", (0.1, 0.004, 0.004), (x, CY - 0.056, TOP + 0.24), charcoal)
    led("seriesx", (x - 0.05, CY - 0.056, TOP + 0.28), m=emit("sx led", rgb("ffffff"), 10.0), r=0.004)

# ------------------------------------------------------------------ the players (right of the TV, on the cloth)
PLAYERS = ["vinyl", "tape", "cd"]
PX, PY = 0.6, 0.2
PT = TOP + 0.004
SPINNERS = {}

def p_vinyl():
    box("tt plinth", (0.43, 0.34, 0.08), (PX, PY, PT + 0.045), walnut, bevel=0.008)
    box("tt deck", (0.42, 0.33, 0.004), (PX, PY, PT + 0.086), black_matte)
    for sx in (-1, 1):
        for sy in (-1, 1):
            cyl(f"tt foot {sx}{sy}", 0.02, 0.01, (PX + sx * 0.18, PY + sy * 0.13, PT + 0.005), rubber)
    cx = PX - 0.04
    cyl("tt platter", 0.15, 0.014, (cx, PY, PT + 0.095), silver)
    rec = cyl("tt record", 0.149, 0.003, (cx, PY, PT + 0.1035), record_m, verts=96)
    lab = cyl("tt label", 0.05, 0.004, (cx, PY, PT + 0.104), label_mat("tt label", rgb("d12f3a"), rgb("f2e6c8")))
    cyl("tt spindle", 0.004, 0.02, (cx, PY, PT + 0.11), chrome)
    piv = Vector((PX + 0.16, PY + 0.12, PT + 0.1))
    cyl("tt pivot", 0.018, 0.03, piv, silver)
    rod("tt arm", piv + Vector((0, 0, 0.012)), Vector((cx + 0.09, PY - 0.07, PT + 0.112)), 0.004, chrome)
    box("tt head", (0.02, 0.03, 0.008), (cx + 0.085, PY - 0.08, PT + 0.112), black, rot=(0, 0, 0.6))
    box("tt start", (0.03, 0.02, 0.006), (PX - 0.17, PY - 0.14, PT + 0.089), silver)
    led("vinyl", (PX + 0.17, PY - 0.14, PT + 0.09), r=0.003)
    SPINNERS["vinyl"] = ([rec, lab], Vector((cx, PY, 0)), 360.0)

def p_tape():   # his turquoise boombox, playing a mixtape
    y = PY + 0.02
    box("bb body", (0.44, 0.12, 0.24), (PX, y, PT + 0.12), turquoise, bevel=0.012)
    box("bb face", (0.42, 0.004, 0.21), (PX, y - 0.061, PT + 0.12), plastic("bb face", rgb("1b5f6a"), 0.4))
    for s in (-1, 1):
        cyl(f"bb speaker {s}", 0.07, 0.01, (PX + s * 0.14, y - 0.064, PT + 0.105), plastic("bb cone", rgb("121214"), 0.7), rot=(math.pi / 2, 0, 0))
        torus(f"bb rim {s}", 0.072, 0.005, (PX + s * 0.14, y - 0.067, PT + 0.105), (math.pi / 2, 0, 0), chrome)
        cyl(f"bb dust {s}", 0.02, 0.012, (PX + s * 0.14, y - 0.067, PT + 0.105), silver, rot=(math.pi / 2, 0, 0))
        box(f"bb tweeter {s}", (0.06, 0.006, 0.022), (PX + s * 0.14, y - 0.064, PT + 0.205), chrome, bevel=0.004)
    box("bb deck", (0.13, 0.006, 0.085), (PX, y - 0.064, PT + 0.11), charcoal)
    box("bb cassette", (0.1, 0.006, 0.063), (PX, y - 0.066, PT + 0.112), cream)
    box("bb cassette label", (0.09, 0.002, 0.022), (PX, y - 0.07, PT + 0.13), plastic("mixtape label", rgb("f6f1e3"), 0.7))
    for k in range(3):
        box(f"bb pen {k}", (0.06 - k * 0.012, 0.001, 0.0015), (PX - 0.008 * k, y - 0.072, PT + 0.136 - k * 0.005), plastic("pen", rgb("1a2b6b"), 0.6))
    box("bb tape window", (0.05, 0.002, 0.016), (PX, y - 0.07, PT + 0.104), smoke)
    reels = []
    for s in (-1, 1):
        rc = Vector((PX + s * 0.024, y - 0.071, PT + 0.104))
        cyl(f"bb reel {s}", 0.007, 0.002, rc, plastic("hub", rgb("f4f4f4"), 0.5), rot=(math.pi / 2, 0, 0))
        for t in range(6):
            a = t * math.pi / 3
            o = box(f"bb tooth {s} {t}", (0.0016, 0.002, 0.004), rc + Vector((math.sin(a) * 0.004, -0.001, math.cos(a) * 0.004)), black, rot=(0, a, 0))
            reels.append((o, rc))
    box("bb window", (0.135, 0.004, 0.09), (PX, y - 0.074, PT + 0.11), smoke)
    for k in range(6):
        box(f"bb key {k}", (0.018, 0.02, 0.012), (PX - 0.05 + k * 0.02, y - 0.03, PT + 0.243), silver, bevel=0.002)
    led("tape", (PX - 0.075, y - 0.062, PT + 0.205), r=0.005)
    for s in (-1, 1):
        rod(f"bb handle post {s}", (PX + s * 0.17, y, PT + 0.24), (PX + s * 0.17, y, PT + 0.29), 0.006, chrome)
    rod("bb handle", (PX - 0.17, y, PT + 0.29), (PX + 0.17, y, PT + 0.29), 0.008, chrome)
    rod("bb antenna", (PX + 0.18, y + 0.04, PT + 0.24), (PX + 0.27, y + 0.08, PT + 0.68), 0.0035, chrome)
    SPINNERS["tape"] = (reels, None, 60.0)

def p_cd():   # a portable CD player on a little stand, tipped up so the disc shows through its lid
    ang = math.radians(48)
    c = Vector((PX - 0.04, PY + 0.03, PT + 0.125))
    rot = (math.pi / 2 - ang, 0, 0)
    n = Vector((0, -math.sin(math.pi / 2 - ang), math.cos(math.pi / 2 - ang)))
    box("cd stand", (0.14, 0.12, 0.006), (c.x, c.y + 0.03, PT + 0.003), clear)
    rod("cd prop", (c.x, c.y + 0.05, PT), c + Vector((0, 0.03, -0.02)), 0.004, clear)
    cyl("cd body", 0.095, 0.026, c, silver, rot=rot, verts=64, bevel=0.006)
    cyl("cd well", 0.082, 0.004, c + n * 0.012, black_matte, rot=rot, verts=64)
    disc = cyl("cd disc", 0.06, 0.0012, c + n * 0.0145, cd_m, rot=rot, verts=96)
    lab = cyl("cd label", 0.045, 0.0016, c + n * 0.0152, label_mat("cd label", rgb("1c1c1c"), rgb("f2c94c")), rot=rot)
    cyl("cd hole", 0.0075, 0.002, c + n * 0.0156, silver, rot=rot)
    torus("cd rim", 0.088, 0.004, c + n * 0.014, rot, chrome)
    led("cd", c + n * 0.014 + Vector((0.07, 0, 0)) - Vector((0, 0, 0.05)), r=0.003)
    # the headphones lying in front
    torus("cd phones band", 0.055, 0.004, (PX + 0.13, PY - 0.09, PT + 0.006), (0, 0, 0), plastic("phones", rgb("cfcfd4"), 0.4))
    for s in (-1, 1):
        cyl(f"cd phones pad {s}", 0.022, 0.012, (PX + 0.13 + s * 0.055, PY - 0.09, PT + 0.008), plastic("pad orange", rgb("ff8a3d"), 0.95))
    SPINNERS["cd"] = ([disc, lab], c, 360.0)
    SPINNERS["cd_axis"] = n

for k, f in enumerate([tv_bw, tv_wood, tv_arcade, tv_crt, tv_flat, tv_laptop, tv_phone, tv_radio]):
    CUR[0] = f"tv-{k}"; f()
for k, f in enumerate([c_nes, c_gameboy, c_snes, c_ps1, c_n64, c_gamecube, c_xbox, c_seriesx]):
    CUR[0] = f"console-{k}"; f()
for k, f in enumerate([p_vinyl, p_tape, p_cd]):
    CUR[0] = f"player-{k}"; f()
CUR[0] = "room"

# ------------------------------------------------------------------ camera: in front of the stand, a little above it
cam_d = bpy.data.cameras.new("cam"); cam_d.lens = 44; cam_d.sensor_width = 36; cam_d.clip_end = 40
cam = bpy.data.objects.new("cam", cam_d); sc.collection.objects.link(cam); sc.camera = cam
cam.location = Vector((0, -3.05, 1.3))
look = Vector((0, 0.35, 0.66))
cam.rotation_euler = (look - cam.location).to_track_quat('-Z', 'Y').to_euler()
sc.render.resolution_x, sc.render.resolution_y = W * 2, H * 2
bpy.context.view_layer.update()

def to_pt(pw):
    v = world_to_camera_view(sc, cam, Vector(pw))
    return (v.x * W, (1 - v.y) * H)

def rect_of(name):
    pts = []
    for o in COLL[name].objects:
        if o.type != 'MESH': continue
        for v in o.bound_box:
            pts.append(to_pt(o.matrix_world @ Vector(v)))
    return [min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts)]

# ------------------------------------------------------------------ light: warm-pink room light, a soft key from the front left
world = bpy.data.worlds.new("room"); sc.world = world; world.use_nodes = True
world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.025, 0.015, 0.02, 1)
def area(name, loc, look_at, size, power, color):
    l = bpy.data.lights.new(name, 'AREA'); l.size = size; l.energy = power; l.color = color
    o = bpy.data.objects.new(name, l); sc.collection.objects.link(o); o.location = loc
    o.rotation_euler = (Vector(look_at) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    o.visible_camera = False; coll("lights").objects.link(o); sc.collection.objects.unlink(o); return o
area("key", (-1.6, -2.4, 2.6), (0, 0.3, 0.6), 2.2, 260, (1.0, 0.82, 0.8))
area("fill", (1.8, -2.6, 1.4), (0, 0.3, 0.7), 2.5, 70, (1.0, 0.62, 0.72))
area("top", (0, -0.6, 3.0), (0, 0.4, 0.5), 3.0, 50, (1.0, 0.85, 0.85))
area("warm right", (2.0, -0.4, 1.0), (0.6, 0.6, 0.7), 1.0, 90, (1.0, 0.45, 0.35))
area("lamp glow", (LX, LY - 0.2, TOP + 0.3), (LX, 0.0, TOP), 0.3, 6, (0.6, 0.3, 1.0))

sc.render.engine = 'CYCLES'
try:
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = 'METAL'; prefs.get_devices()
    for d in prefs.devices: d.use = True
    sc.cycles.device = 'GPU'
except Exception as e:
    print("GPU not available:", e)
sc.cycles.samples = SAMPLES; sc.cycles.use_denoising = True; sc.cycles.seed = 3
sc.view_settings.view_transform = 'AgX'
try: sc.view_settings.look = 'AgX - Medium High Contrast'
except Exception: pass
sc.render.image_settings.file_format = 'PNG'; sc.render.image_settings.color_mode = 'RGBA'

# ------------------------------------------------------------------ where things land, in window points
MARGIN = 46
def crop_of(r):
    return [max(0, math.floor(r[0] - MARGIN)), max(0, math.floor(r[1] - MARGIN * 0.6)), min(W, math.ceil(r[2] + MARGIN)), min(H, math.ceil(r[3] + MARGIN * 0.5))]

layout = {"W": W, "H": H, "tvs": [], "consoles": [], "players": []}
for k, key in enumerate(TVS):
    r = rect_of(f"tv-{k}")
    layout["tvs"].append({"key": key, "hit": r, "crop": crop_of(r), "screen": [to_pt(p) for p in SCREENS[key]]})
for k, key in enumerate(CONSOLES):
    r = rect_of(f"console-{k}")
    layout["consoles"].append({"key": key, "hit": r, "crop": crop_of(r), "leds": [to_pt(p) for p in LEDS.get(key, [])]})
for k, key in enumerate(PLAYERS):
    r = rect_of(f"player-{k}")
    layout["players"].append({"key": key, "hit": r, "crop": crop_of(r), "frames": SPIN[key], "leds": [to_pt(p) for p in LEDS.get(key, [])]})
stand = [to_pt((SX0, SY0, TOP)), to_pt((SX1, SY0, TOP)), to_pt((SX0, SY0, 0.17)), to_pt((SX1, SY0, 0.17))]
layout["standFront"] = [stand[0][0], stand[0][1], stand[1][0], stand[2][1]]
layout["slots"] = {"console": to_pt((CX, -0.02, TOP)), "tv": to_pt((0, -0.02, TOP)), "player": to_pt((PX, -0.02, TOP))}
layout["lava"] = to_pt((LX, LY, TOP + 0.22))
json.dump(layout, open(os.path.join(OUT, "layout.json"), "w"), indent=1)
print("LAYOUT", json.dumps(layout))
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "room.blend"))
if "--layout-only" in argv:
    sys.exit(0)

# ------------------------------------------------------------------ renders
def show_only(name):
    """the room plus one thing (or none)"""
    for n, c in COLL.items():
        if n in ("room", "lights"): continue
        c.hide_render = (n != name)

def as_catchers(on):
    for o in COLL["room"].objects:
        o.is_shadow_catcher = on

def render_to(path, crop=None):
    if crop:
        sc.render.use_border = True; sc.render.use_crop_to_border = True
        sc.render.border_min_x, sc.render.border_max_x = crop[0] / W, crop[2] / W
        sc.render.border_min_y, sc.render.border_max_y = 1 - crop[3] / H, 1 - crop[1] / H
    else:
        sc.render.use_border = False
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)

def spin(key, frac):
    objs, centre, period = SPINNERS[key]
    ang = math.radians(period * frac)
    if key == "tape":
        for o, rc in objs:
            if "base_loc" not in o:
                o["base_loc"] = list(o.location); o["base_rot"] = list(o.rotation_euler)
            bl = Vector(o["base_loc"]); br = o["base_rot"]
            d = bl - rc
            rd = Matrix.Rotation(-ang, 4, 'Y') @ d
            o.location = rc + rd; o.rotation_euler = (br[0], br[1] - ang, br[2])
        return
    axis = SPINNERS["cd_axis"] if key == "cd" else Vector((0, 0, 1))
    for o in objs:
        if "base_q" not in o:
            o.rotation_mode = 'QUATERNION'; o["base_q"] = list(o.rotation_quaternion)
        from mathutils import Quaternion
        o.rotation_mode = 'QUATERNION'
        o.rotation_quaternion = Quaternion(axis, -ang) @ Quaternion(o["base_q"])

if "--preview" in argv:   # one whole picture with things in place, for checking the framing
    i = argv.index("--preview")
    pick = argv[i + 1].split(",") if len(argv) > i + 1 else ["tv-3", "console-5", "player-1"]
    for n, c in COLL.items():
        if n in ("room", "lights"): continue
        c.hide_render = n not in pick
    sc.render.film_transparent = False
    render_to(os.path.join(OUT, "preview-" + "-".join(pick) + ".png")); sys.exit(0)

if ONLY in (None, "room"):
    show_only(None); as_catchers(False); sc.render.film_transparent = False
    render_to(os.path.join(OUT, "room.png"))
as_catchers(True); sc.render.film_transparent = True
for k in range(len(TVS)):
    if ONLY in (None, "tvs", f"tv-{k}"):
        show_only(f"tv-{k}"); render_to(os.path.join(OUT, f"tv-{k}.png"), layout["tvs"][k]["crop"])
for k in range(len(CONSOLES)):
    if ONLY in (None, "consoles", f"console-{k}"):
        show_only(f"console-{k}"); render_to(os.path.join(OUT, f"console-{k}.png"), layout["consoles"][k]["crop"])
for k, key in enumerate(PLAYERS):
    if ONLY in (None, "players", f"player-{k}"):
        show_only(f"player-{k}")
        for f in range(SPIN[key]):
            spin(key, f / SPIN[key])
            render_to(os.path.join(OUT, f"player-{k}-{f}.png"), layout["players"][k]["crop"])
        spin(key, 0)
print("DONE", OUT)
