# FROST CAB's window art: every amp head, cabinet and pedal the rig has, built in Blender from primitives and rendered
# one at a time on a transparent film (their shadows kept), so the window can stand the chosen ones on the stage.
# His picks 2026-11-22: "more like frost room where you actually switch out the cab head and pedals", "3D like Frost
# Room", the three painted stages kept as the back wall (concept/walls/, the amps painted out).
#
#   /Applications/Blender.app/Contents/MacOS/Blender -b -P art/build_cab.py -- art/out [samples] [--layout-only] [--only NAME] [--preview]
#
# Writes (2x for a Retina screen; the window is 1280 x 800 points):
#   cab-<k>.png          cabinet k (CABS: the rig's five cabinets, then the rotary speaker as a 122 and as a Vibratone), alone
#   head-<j>-<k>.png     amp head j (the rig's Amp choice j+1) standing on cabinet k's top (k = len(CABS): on the floor)
#   pedal-<code>.png     each pedal on the floor, from the pedal camera, centred on its own front edge
#   layout.json          where each picture goes and its click area, in window points
# Look-alikes, not copies: no logos, no lettering, no downloaded models. Sizes are for the picture, not to scale:
# pedals are drawn bigger than life so their knobs read in front of the stack.
import bpy, bmesh, math, json, os, sys
from mathutils import Vector
from bpy_extras.object_utils import world_to_camera_view

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
pos = [a for a in argv if not a.startswith("--") and (argv.index(a) == 0 or argv[argv.index(a) - 1] != "--only")]
OUT = os.path.abspath(pos[0] if pos else "art/out")
SAMPLES = int(pos[1]) if len(pos) > 1 else 96
ONLY = argv[argv.index("--only") + 1] if "--only" in argv else None
def want(*names):   # --only takes one name or a comma list (cabs, heads, pedals, cab-K, head-J-K, pedal-CODE)
    return ONLY is None or any(n in ONLY.split(",") for n in names)
os.makedirs(OUT, exist_ok=True)
W, H = 1280, 800

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene

# ------------------------------------------------------------------ materials
def rgb(h):
    h = h.lstrip("#"); c = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return tuple((x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4) for x in c) + (1,)

def mat(name, col, rough=0.5, metal=0.0, **k):
    m = bpy.data.materials.new(name); m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = col; p.inputs["Roughness"].default_value = rough; p.inputs["Metallic"].default_value = metal
    for key, v in k.items(): p.inputs[key].default_value = v
    return m

def textured(name, rough=0.7, metal=0.0, kind="noise", scale=40.0, stops=(), bump=0.0, coords="Object"):
    """a colour ramp over a procedural pattern, optionally bumped (tolex grain, grille weave, wood)"""
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; p = nt.nodes["Principled BSDF"]
    p.inputs["Roughness"].default_value = rough; p.inputs["Metallic"].default_value = metal
    tc = nt.nodes.new("ShaderNodeTexCoord")
    if kind == "noise":
        t = nt.nodes.new("ShaderNodeTexNoise"); t.inputs["Scale"].default_value = scale; t.inputs["Detail"].default_value = 10; out = t.outputs["Fac"]
    elif kind == "checker":
        t = nt.nodes.new("ShaderNodeTexChecker"); t.inputs["Scale"].default_value = scale
        t.inputs["Color1"].default_value = (1, 1, 1, 1); t.inputs["Color2"].default_value = (0, 0, 0, 1); out = t.outputs["Fac"]
    elif kind == "wave":
        t = nt.nodes.new("ShaderNodeTexWave"); t.inputs["Scale"].default_value = scale; t.inputs["Distortion"].default_value = 4; out = t.outputs["Fac"]
    elif kind == "stripes":   # horizontal slats (wave bands, no distortion)
        t = nt.nodes.new("ShaderNodeTexWave"); t.wave_type = 'BANDS'; t.bands_direction = 'Z'; t.inputs["Scale"].default_value = scale
        t.inputs["Distortion"].default_value = 0; out = t.outputs["Fac"]
    nt.links.new(tc.outputs[coords], t.inputs["Vector"])
    r = nt.nodes.new("ShaderNodeValToRGB"); el = r.color_ramp.elements
    el[0].position, el[0].color = stops[0]; el[1].position, el[1].color = stops[-1]
    for s in stops[1:-1]:
        e = el.new(s[0]); e.color = s[1]
    nt.links.new(out, r.inputs["Fac"]); nt.links.new(r.outputs["Color"], p.inputs["Base Color"])
    if bump > 0:
        b = nt.nodes.new("ShaderNodeBump"); b.inputs["Strength"].default_value = bump
        nt.links.new(out, b.inputs["Height"]); nt.links.new(b.outputs["Normal"], p.inputs["Normal"])
    return m

def glow(name, col, strength):
    m = mat(name, (0, 0, 0, 1)); p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Emission Color"].default_value = col; p.inputs["Emission Strength"].default_value = strength; return m

tolex = textured("tolex", 0.62, kind="noise", scale=260, stops=[(0, rgb("0c0b0b")), (1, rgb("232120"))], bump=0.35)
tolex_brown = textured("tolex brown", 0.6, kind="noise", scale=220, stops=[(0, rgb("3a2414")), (1, rgb("5e3c22"))], bump=0.3)
basket = textured("basketweave", 0.85, kind="checker", scale=220, stops=[(0, rgb("1c1813")), (0.5, rgb("6b5a3e")), (1, rgb("b39a6b"))], bump=0.25)
silver_grille = textured("silver sparkle", 0.45, metal=0.35, kind="noise", scale=900, stops=[(0, rgb("3e4146")), (0.6, rgb("8b8f96")), (1, rgb("dde0e4"))], bump=0.2)
tan_grille = textured("tan grille", 0.85, kind="checker", scale=260, stops=[(0, rgb("6e5a40")), (1, rgb("b49c74"))], bump=0.2)
wheat = textured("wheat grille", 0.85, kind="checker", scale=200, stops=[(0, rgb("8a6f45")), (1, rgb("d8bd86"))], bump=0.25)
walnut = textured("walnut", 0.4, kind="wave", scale=6, stops=[(0, rgb("3b200f")), (0.5, rgb("6a3b1c")), (1, rgb("8f5428"))], bump=0.05)
louvre = textured("louvres", 0.55, kind="stripes", scale=30, stops=[(0, rgb("140b05")), (0.45, rgb("140b05")), (0.55, rgb("6a3b1c")), (1, rgb("6a3b1c"))])
grey_tweed = textured("grey tweed", 0.7, kind="wave", scale=180, stops=[(0, rgb("1c1d20")), (0.5, rgb("3a3b40")), (1, rgb("5a5b61"))], bump=0.3)
dark_grille = textured("dark grille", 0.85, kind="checker", scale=240, stops=[(0, rgb("0b0b0c")), (1, rgb("2c2d31"))], bump=0.2)
gold = mat("gold panel", rgb("c9a24a"), 0.3, 0.85)
chrome = mat("chrome", rgb("d9dadd"), 0.12, 1.0)
brushed = textured("brushed", 0.32, metal=0.95, kind="noise", scale=600, stops=[(0, rgb("9a9ca0")), (1, rgb("d2d4d8"))])
black = mat("black", rgb("0d0d0e"), 0.4)
blackface = mat("blackface panel", rgb("101012"), 0.25)
piping = mat("piping", rgb("e8e2d2"), 0.4)
rubber = textured("rubber", 0.9, kind="stripes", scale=60, stops=[(0, rgb("060606")), (0.5, rgb("060606")), (0.6, rgb("2a2a2a")), (1, rgb("2a2a2a"))])
knob_black = mat("knob black", rgb("111112"), 0.3)
knob_cream = mat("knob cream", rgb("e9e1c8"), 0.35)
led_on = glow("led", rgb("ff3b2a"), 18)
jewel = glow("jewel", rgb("ff2a1a"), 12)
amber = glow("amber", rgb("ffb547"), 10)

# ------------------------------------------------------------------ shapes, each owned by one collection
COLL = {}
CUR = ["none"]
def coll(name):
    if name not in COLL:
        c = bpy.data.collections.new(name); sc.collection.children.link(c); COLL[name] = c
    return COLL[name]
def own(o):
    for c in list(o.users_collection): c.objects.unlink(o)
    coll(CUR[0]).objects.link(o); return o
def put(o, m):
    o.data.materials.clear(); o.data.materials.append(m); return o
def box(name, size, loc, m, bevel=0.0, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc, rotation=rot)
    o = bpy.context.object; o.name = name; o.scale = size; bpy.ops.object.transform_apply(scale=True)
    if bevel > 0:
        b = o.modifiers.new("bevel", "BEVEL"); b.width = bevel; b.segments = 3; b.harden_normals = True
        bpy.ops.object.shade_smooth()
    return own(put(o, m))
def cyl(name, r, depth, loc, m, rot=(0, 0, 0), verts=40, bevel=0.0):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=depth, location=loc, rotation=rot)
    o = bpy.context.object; o.name = name
    if bevel > 0:
        b = o.modifiers.new("bevel", "BEVEL"); b.width = bevel; b.segments = 2; b.harden_normals = True
    bpy.ops.object.shade_smooth(); return own(put(o, m))
def sphere(name, r, loc, m, scale=(1, 1, 1)):
    bpy.ops.mesh.primitive_uv_sphere_add(radius=r, location=loc, segments=24, ring_count=12)
    o = bpy.context.object; o.name = name; o.scale = scale; bpy.ops.object.shade_smooth(); return own(put(o, m))
def profile(name, pts, x0, x1, m, bevel=0.0):
    """a shape drawn side-on as (y, z) pairs and pushed out from x0 to x1"""
    me = bpy.data.meshes.new(name); bm = bmesh.new()
    L = [bm.verts.new((x0, y, z)) for y, z in pts]; R = [bm.verts.new((x1, y, z)) for y, z in pts]
    bm.faces.new(L[::-1]); bm.faces.new(R)
    for i in range(len(pts)):
        j = (i + 1) % len(pts); bm.faces.new((L[i], L[j], R[j], R[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); sc.collection.objects.link(o)
    if bevel > 0:
        b = o.modifiers.new("bevel", "BEVEL"); b.width = bevel; b.segments = 3; b.harden_normals = True
    return own(put(o, m))
def knob(name, x, y, z, r, m=knob_black, skirt=None, h=None):
    """an amp or pedal knob standing on a face that looks -y (amp front) when y is given as the face's y"""
    h = h or r * 1.1
    cyl(name, r, h, (x, y - h / 2, z), m, rot=(math.pi / 2, 0, 0), bevel=r * 0.15)
    if skirt: cyl(name + " skirt", r * 1.35, h * 0.25, (x, y - h * 0.12, z), skirt, rot=(math.pi / 2, 0, 0))
def top_knob(name, x, y, ztop, r, m=knob_black, h=None):
    """a knob standing up on a pedal's top"""
    h = h or r * 1.0
    cyl(name, r, h, (x, y, ztop + h / 2), m, bevel=r * 0.18)
    box(name + " mark", (r * 0.18, r * 0.9, 0.002), (x, y - r * 0.45, ztop + h + 0.0005), piping)

# ------------------------------------------------------------------ the cabinets (the rig's Cabinet choices, in order)
# Each stands with its front at y = 0, centred on x = 0, on the floor. TOPS[k] = the height a head stands at on it.
CABS = ["marshall_1960a", "vibroverb_1x15", "super_reverb_4x10", "deluxe_1x12", "dumble_4x12", "rotary_122"]
TOPS = {}

def fender_combo_front(w, h, d, grille_h):
    """a blackface Fender cabinet: black tolex box, a black strip on top of the front, a silver grille, white piping"""
    box("box", (w, d, h), (0, d / 2, h / 2), tolex, bevel=0.012)
    box("top strip", (w - 0.04, 0.006, h - grille_h - 0.05), (0, -0.003, h - (h - grille_h - 0.05) / 2 - 0.02), blackface)
    box("grille", (w - 0.05, 0.006, grille_h), (0, -0.003, 0.025 + grille_h / 2), silver_grille)
    for s in (-1, 1):
        box(f"piping v {s}", (0.006, 0.008, grille_h + 0.01), (s * (w - 0.05) / 2, -0.004, 0.025 + grille_h / 2), piping)
    box("piping top", (w - 0.04, 0.008, 0.006), (0, -0.004, 0.03 + grille_h), piping)
    box("handle", (0.2, 0.05, 0.02), (0, d / 2, h + 0.01), black, bevel=0.006)
    for s in (-1, 1):
        box(f"handle cap {s}", (0.03, 0.05, 0.03), (s * 0.11, d / 2, h + 0.008), chrome, bevel=0.005)
    for sx in (-1, 1):   # the corner protectors
        for z in (0.0, h):
            sphere(f"corner {sx} {z}", 0.022, (sx * w / 2, 0.0, z), chrome, scale=(1, 0.7, 0.7))

def cab_marshall_1960a():   # the angled 4x12: slanted top half, basketweave grille, white piping, a top handle each side
    w, d0, d1, h = 0.78, 0.36, 0.26, 0.76
    profile("box", [(0, 0), (d0, 0), (d0, h), (d0 - d1, h), (0, h * 0.5)], -w / 2, w / 2, tolex, bevel=0.012)
    # the grille: lower half flat, upper half on the slant
    slant = math.atan2(d0 - d1, h * 0.5)
    box("grille low", (w - 0.06, 0.006, h * 0.5 - 0.03), (0, -0.003, h * 0.25 + 0.0), basket)
    box("grille high", (w - 0.06, 0.006, h * 0.5 / math.cos(slant) - 0.05), ((0), (d0 - d1) / 2 - 0.003, h * 0.75 - 0.005), basket, rot=(-slant, 0, 0))
    box("piping mid", (w - 0.05, 0.01, 0.006), (0, -0.002, h * 0.5), piping)
    for s in (-1, 1):
        box(f"handle {s}", (0.03, 0.12, 0.03), (s * (w / 2 + 0.012), d0 / 2, h * 0.62), black, bevel=0.008)
    box("logo plate", (0.16, 0.008, 0.035), (0, (d0 - d1) * 0.85 - 0.006, h * 0.9), gold, bevel=0.003, rot=(-slant, 0, 0))
    for sx in (-1, 1):
        sphere(f"corner {sx}", 0.022, (sx * w / 2, 0.0, 0.0), chrome, scale=(1, 0.7, 0.7))
    TOPS["marshall_1960a"] = (h, (d0 - d1) + d1 / 2)

def cab_vibroverb():   # the 1x15 cabinet: silver grille, black strip
    fender_combo_front(0.66, 0.52, 0.26, 0.38); TOPS["vibroverb_1x15"] = (0.52 + 0.02, 0.13)
def cab_super_reverb():   # the tall 4x10
    fender_combo_front(0.62, 0.9, 0.26, 0.74); TOPS["super_reverb_4x10"] = (0.9 + 0.02, 0.13)
def cab_deluxe():   # the small 1x12
    fender_combo_front(0.52, 0.42, 0.24, 0.3); TOPS["deluxe_1x12"] = (0.42 + 0.02, 0.12)
def cab_dumble():   # a closed-back 4x12, black tolex, tan grille, no piping
    w, h, d = 0.76, 0.74, 0.34
    box("box", (w, d, h), (0, d / 2, h / 2), tolex, bevel=0.015)
    box("grille", (w - 0.06, 0.006, h - 0.07), (0, -0.003, h / 2), tan_grille)
    for s in (-1, 1):
        box(f"handle {s}", (0.03, 0.12, 0.03), (s * (w / 2 + 0.012), d / 2, h * 0.6), black, bevel=0.008)
    for sx in (-1, 1):
        for z in (0.0, h):
            sphere(f"corner {sx} {z}", 0.022, (sx * w / 2, 0.0, z), chrome, scale=(1, 0.7, 0.7))
    TOPS["dumble_4x12"] = (h, d / 2)
def cab_rotary():   # the Leslie 122-style rotary speaker: a walnut cabinet, louvres at the top and the bottom, a lid
    w, h, d = 0.68, 0.98, 0.5
    box("body", (w, d, h), (0, d / 2, h / 2), walnut, bevel=0.012)
    box("lid", (w + 0.03, d + 0.03, 0.03), (0, d / 2, h + 0.015), walnut, bevel=0.01)
    box("louvres top", (w - 0.1, 0.006, 0.3), (0, -0.003, h - 0.22), louvre)
    box("louvres low", (w - 0.1, 0.006, 0.26), (0, -0.003, 0.25), louvre)
    box("panel mid", (w - 0.08, 0.008, 0.16), (0, -0.004, 0.5), walnut, bevel=0.004)
    box("plinth", (w - 0.02, d - 0.04, 0.05), (0, d / 2, 0.025), mat("plinth", rgb("1a0f07"), 0.6))
    TOPS["rotary_122"] = (h + 0.03, d / 2)

def cab_vibratone():   # the Vibratone (a Leslie 16 in Fender clothes): a tall black cabinet, a silver grille over the drum's slots
    w, h, d = 0.5, 0.82, 0.4
    box("box", (w, d, h), (0, d / 2, h / 2), tolex, bevel=0.012)
    box("grille", (w - 0.05, 0.006, h - 0.12), (0, -0.003, h / 2 - 0.02), silver_grille)
    for i in range(7):
        box(f"slot {i}", (w - 0.12, 0.008, 0.022), (0, -0.006, 0.14 + i * 0.075), mat("slot", rgb("16171a"), 0.5))
    box("top strip", (w - 0.04, 0.006, 0.07), (0, -0.003, h - 0.05), blackface)
    box("handle", (0.18, 0.05, 0.02), (0, d / 2, h + 0.01), black, bevel=0.006)
    for sx in (-1, 1):
        for z in (0.0, h):
            sphere(f"corner {sx} {z}", 0.02, (sx * w / 2, 0.0, z), chrome, scale=(1, 0.7, 0.7))
    TOPS["vibratone"] = (h + 0.02, d / 2)

CABS.append("vibratone")
CAB_BUILDERS = [cab_marshall_1960a, cab_vibroverb, cab_super_reverb, cab_deluxe, cab_dumble, cab_rotary, cab_vibratone]
for k, f in enumerate(CAB_BUILDERS):
    CUR[0] = f"cab-{k}"; f()

# ------------------------------------------------------------------ the amp heads (the rig's Amp choices 1..3)
HEADS = ["plexi", "blackface", "dumble", "bassbreaker15"]
def head_plexi(z0, yc):   # a 100-watt plexi head: black tolex, white piping, a gold panel across the top of the front
    w, h, d = 0.74, 0.27, 0.22
    y0 = yc - d / 2
    box("box", (w, d, h), (0, yc, z0 + h / 2), tolex, bevel=0.01)
    box("grille", (w - 0.05, 0.006, h * 0.42), (0, y0 - 0.003, z0 + h * 0.26), basket)
    box("panel", (w - 0.05, 0.008, h * 0.36), (0, y0 - 0.004, z0 + h * 0.7), gold, bevel=0.002)
    box("piping", (w - 0.04, 0.01, 0.006), (0, y0 - 0.004, z0 + h * 0.5), piping)
    for i in range(10):
        knob(f"knob {i}", -0.27 + i * 0.054, y0 - 0.008, z0 + h * 0.7, 0.012, knob_black, h=0.016)
    cyl("jewel", 0.009, 0.01, (0.33, y0 - 0.01, z0 + h * 0.7), jewel, rot=(math.pi / 2, 0, 0))
    box("handle", (0.2, 0.04, 0.018), (0, yc, z0 + h + 0.009), black, bevel=0.006)
    return (w, h)
def head_blackface(z0, yc):   # a blackface Fender head: black tolex, the black faceplate with skirted chrome knobs
    w, h, d = 0.64, 0.25, 0.24
    y0 = yc - d / 2
    box("box", (w, d, h), (0, yc, z0 + h / 2), tolex, bevel=0.01)
    box("faceplate", (w - 0.04, 0.008, h * 0.55), (0, y0 - 0.004, z0 + h * 0.55), blackface, bevel=0.002)
    for z in (0.32, 0.78):
        box(f"faceplate line {z}", (w - 0.06, 0.009, 0.003), (0, y0 - 0.005, z0 + h * z), brushed)
    for i in range(9):
        knob(f"knob {i}", -0.24 + i * 0.055, y0 - 0.008, z0 + h * 0.55, 0.011, knob_black, skirt=chrome, h=0.016)
    cyl("jewel", 0.009, 0.01, (0.28, y0 - 0.01, z0 + h * 0.55), jewel, rot=(math.pi / 2, 0, 0))
    box("handle", (0.18, 0.04, 0.018), (0, yc, z0 + h + 0.009), black, bevel=0.006)
    for sx in (-1, 1):
        for z in (z0, z0 + h):
            sphere(f"corner {sx} {z}", 0.016, (sx * w / 2, y0, z), chrome, scale=(1, 0.7, 0.7))
    return (w, h)
def head_dumble(z0, yc):   # a Dumble-style head: black tolex, a tan grille below, a black faceplate with cream knobs
    w, h, d = 0.7, 0.27, 0.25
    y0 = yc - d / 2
    box("box", (w, d, h), (0, yc, z0 + h / 2), tolex, bevel=0.012)
    box("grille", (w - 0.05, 0.006, h * 0.4), (0, y0 - 0.003, z0 + h * 0.25), tan_grille)
    box("faceplate", (w - 0.05, 0.008, h * 0.38), (0, y0 - 0.004, z0 + h * 0.7), blackface, bevel=0.002)
    for i in range(8):
        knob(f"knob {i}", -0.25 + i * 0.065, y0 - 0.008, z0 + h * 0.7, 0.012, knob_cream, h=0.016)
    cyl("jewel", 0.009, 0.01, (0.3, y0 - 0.01, z0 + h * 0.7), amber, rot=(math.pi / 2, 0, 0))
    box("handle", (0.2, 0.04, 0.018), (0, yc, z0 + h + 0.009), black, bevel=0.006)
    return (w, h)
def head_bassbreaker15(z0, yc):   # his Bassbreaker 15 as a head, in its own window's colours: dark grey tweed, a black strap,
    # a silver control strip across the top of the front with black pointer knobs and a white jewel, a dark grille below
    w, h, d = 0.5, 0.25, 0.24
    y0 = yc - d / 2
    box("box", (w, d, h), (0, yc, z0 + h / 2), grey_tweed, bevel=0.012)
    box("strap", (w + 0.002, d * 0.35, 0.02), (0, yc, z0 + h - 0.006), black, bevel=0.004)
    box("strip", (w - 0.04, 0.008, h * 0.3), (0, y0 - 0.004, z0 + h * 0.76), brushed, bevel=0.002)
    box("grille", (w - 0.04, 0.006, h * 0.5), (0, y0 - 0.003, z0 + h * 0.32), dark_grille)
    box("bright", (0.014, 0.012, 0.02), (-0.2, y0 - 0.01, z0 + h * 0.76), black, bevel=0.002)
    for i in range(7):
        x = -0.165 + i * 0.05
        knob(f"knob {i}", x, y0 - 0.008, z0 + h * 0.76, 0.012, knob_black, h=0.016)
        box(f"pointer {i}", (0.002, 0.003, 0.01), (x, y0 - 0.0165, z0 + h * 0.76 + 0.005), piping)
    cyl("jewel", 0.009, 0.01, (0.205, y0 - 0.01, z0 + h * 0.76), mat("white jewel", rgb("f4f6fa"), 0.2), rot=(math.pi / 2, 0, 0))
    box("handle", (0.16, 0.04, 0.018), (0, yc, z0 + h + 0.009), black, bevel=0.006)
    for sx in (-1, 1):
        for z in (z0, z0 + h):
            sphere(f"corner {sx} {z}", 0.015, (sx * w / 2, y0, z), chrome, scale=(1, 0.7, 0.7))
    return (w, h)
HEAD_BUILDERS = [head_plexi, head_blackface, head_dumble, head_bassbreaker15]
# a head on every cabinet, and on the floor when there is none
SEATS = [TOPS[c] for c in CABS] + [(0.0, 0.14)]
for j, f in enumerate(HEAD_BUILDERS):
    for k, (z0, yc) in enumerate(SEATS):
        CUR[0] = f"head-{j}-{k}"; f(z0, yc)

# ------------------------------------------------------------------ the pedals, each alone at PX, its front edge on y = 0
PX = 30.0
def boss(name, col, knobs, extra=None):
    """a Boss compact pedal: the body, the hinged pedal plate with its rubber pad, knobs in a row, the lamp"""
    m = mat(name + " paint", col, 0.35)
    w, d, h = 0.074, 0.13, 0.05
    box("body", (w, d, h * 0.75), (PX, d / 2, h * 0.375), m, bevel=0.004)
    box("panel", (w, 0.042, h * 0.25), (PX, d - 0.021, h * 0.75 + h * 0.125), m, bevel=0.003)
    plate = profile("plate", [(0.004, h * 0.62), (d - 0.046, h * 0.98), (d - 0.046, h * 0.72), (0.004, h * 0.5)], PX - w / 2 + 0.003, PX + w / 2 - 0.003, m, bevel=0.003)
    box("pad", (w - 0.016, 0.06, 0.003), (PX, 0.044, h * 0.78), rubber, rot=(-math.atan2(h * 0.36, d - 0.05), 0, 0))
    n = len(knobs)
    for i, kc in enumerate(knobs):
        top_knob(f"knob {i}", PX - (n - 1) * 0.0105 + i * 0.021, d - 0.02, h, 0.0085, kc)
    cyl("lamp", 0.003, 0.003, (PX + w / 2 - 0.012, d - 0.04, h * 0.99), led_on)
    if extra: extra(m)
def compact_box(name, col, w, d, h, knobs, foot=True, metal=0.0, rough=0.35, lamp=True):
    """a plain die-cast box: knobs on the top's back half, a chrome footswitch on its front half"""
    m = mat(name + " paint", col, rough, metal) if isinstance(col, tuple) else col
    box("body", (w, d, h), (PX, d / 2, h / 2), m, bevel=0.005)
    for i, (x, y, r, kc) in enumerate(knobs):
        top_knob(f"knob {i}", PX + x, y, h, r, kc)
    if foot:
        cyl("foot nut", 0.009, 0.006, (PX, 0.03, h + 0.003), chrome)
        cyl("foot", 0.006, 0.016, (PX, 0.03, h + 0.014), chrome, bevel=0.002)
    if lamp: cyl("lamp", 0.003, 0.003, (PX + w / 2 - 0.012, d - 0.015, h + 0.0015), led_on)
    return m

def p_wah():   # the Vox-style wah: chrome base, black rubber treadle rocked up
    w, d = 0.1, 0.18
    profile("base", [(0, 0), (d, 0), (d, 0.04), (0, 0.035)], PX - w / 2, PX + w / 2, chrome, bevel=0.006)
    t = profile("treadle", [(0.005, 0.045), (d - 0.005, 0.075), (d - 0.005, 0.06), (0.005, 0.038)], PX - w / 2 + 0.004, PX + w / 2 - 0.004, black, bevel=0.004)
    box("pad", (w - 0.02, d - 0.04, 0.003), (PX, d / 2, 0.061), rubber, rot=(-math.atan2(0.03, d - 0.01), 0, 0))
def p_octavia():   # the Octavia: a small polished-silver box, two knobs
    compact_box("octavia", brushed, 0.08, 0.1, 0.045, [(-0.018, 0.075, 0.009, knob_black), (0.018, 0.075, 0.009, knob_black)])
def p_fuzzface():   # the Fuzz Face: a red round body, two knobs for eyes, the footswitch for a mouth
    m = mat("fuzz red", rgb("b3241c"), 0.35)
    cyl("body", 0.06, 0.045, (PX, 0.062, 0.0225), m, verts=64, bevel=0.008)
    for s in (-1, 1): top_knob(f"knob {s}", PX + s * 0.024, 0.085, 0.045, 0.01, knob_black)
    cyl("foot nut", 0.009, 0.006, (PX, 0.035, 0.048), chrome); cyl("foot", 0.006, 0.016, (PX, 0.035, 0.058), chrome)
    bpy.ops.mesh.primitive_torus_add(major_radius=0.058, minor_radius=0.003, location=(PX, 0.062, 0.044)); o = bpy.context.object; o.name = "rim"; bpy.ops.object.shade_smooth(); own(put(o, chrome))
def p_tubescreamer():   # the green overdrive: three knobs (the middle one small), the big rectangular switch plate
    m = mat("ts green", rgb("3f8f4a"), 0.32)
    w, d, h = 0.074, 0.125, 0.048
    box("body", (w, d, h), (PX, d / 2, h / 2), m, bevel=0.006)
    for x, r in ((-0.022, 0.009), (0.0, 0.0065), (0.022, 0.009)):
        top_knob(f"knob {x}", PX + x, d - 0.022, h, r, knob_black)
    box("switch", (w - 0.016, 0.05, 0.012), (PX, 0.032, h + 0.006), m, bevel=0.003)
    box("switch edge", (w - 0.012, 0.054, 0.004), (PX, 0.032, h + 0.001), black, bevel=0.001)
    cyl("lamp", 0.003, 0.003, (PX, d - 0.048, h + 0.0015), led_on)
def p_ds1():   # the orange Boss distortion
    boss("ds1", rgb("f08519"), [knob_black, knob_black, knob_black])
def p_univibe():   # the Uni-Vibe: a dark box with a silver panel and three knobs, a small rocker for the speed
    m = compact_box("univibe", rgb("1c1c1f"), 0.1, 0.1, 0.05, [(-0.03, 0.075, 0.009, knob_black), (0.0, 0.075, 0.009, knob_black), (0.03, 0.075, 0.009, knob_black)], foot=False)
    box("panel", (0.094, 0.05, 0.002), (PX, 0.074, 0.0505), brushed)
    profile("rocker", [(0.005, 0.052), (0.045, 0.062), (0.045, 0.055), (0.005, 0.05)], PX - 0.03, PX + 0.03, black, bevel=0.002)
def p_ph3():   # the blue Boss phaser: four knobs
    boss("ph3", rgb("2f6fb3"), [knob_black, knob_black, knob_black, knob_black])
def p_ce2():   # the pale-blue Boss chorus: two knobs
    boss("ce2", rgb("8fc6ea"), [knob_black, knob_black])
def p_tapeecho():   # the tape echo: black tolex box, a brushed top with the tape window and four knobs
    box("body", (0.11, 0.09, 0.06), (PX, 0.045, 0.03), tolex, bevel=0.006)
    box("top", (0.104, 0.084, 0.002), (PX, 0.045, 0.0605), brushed)
    box("window", (0.05, 0.026, 0.002), (PX - 0.018, 0.032, 0.0615), mat("tape window", rgb("2a1a0c"), 0.15))
    for i in range(4):
        top_knob(f"knob {i}", PX - 0.036 + i * 0.024, 0.073, 0.0615, 0.0075, knob_cream)
    cyl("foot nut", 0.008, 0.006, (PX + 0.032, 0.03, 0.063), chrome); cyl("foot", 0.005, 0.014, (PX + 0.032, 0.03, 0.072), chrome)
    cyl("lamp", 0.003, 0.003, (PX + 0.047, 0.03, 0.0615), led_on)
def p_springreverb():   # the spring reverb unit: brown tolex, a wheat grille on its front, three knobs on top
    w, d, h = 0.11, 0.08, 0.065
    box("body", (w, d, h), (PX, d / 2, h / 2), tolex_brown, bevel=0.006)
    box("grille", (w - 0.016, 0.003, h - 0.02), (PX, -0.0015, h / 2), wheat)
    box("top", (w - 0.01, 0.04, 0.002), (PX, d - 0.024, h + 0.001), blackface)
    for i in range(3):
        top_knob(f"knob {i}", PX - 0.03 + i * 0.03, d - 0.024, h + 0.002, 0.008, knob_cream)
    cyl("lamp", 0.003, 0.003, (PX + w / 2 - 0.01, d - 0.008, h + 0.002), led_on)

def p_bassmaker():   # the Bass Maker, in its own window's look: a charcoal box with a pale band, five knobs in a row
    m = compact_box("bassmaker", rgb("2c2e34"), 0.11, 0.1, 0.05, [(-0.035 + i * 0.0165, 0.074, 0.0072, knob_cream) for i in range(5)])
    box("band", (0.106, 0.012, 0.002), (PX, 0.056, 0.0505), mat("pale band", rgb("cfc8b4"), 0.4))
def p_basspresence():   # Bass Presence (2026-11-24), in its own window's look: a wide dark-slate box with the cream stripe
    # across its front, six knobs over four (its window's two rows), the footswitch and its light on the right
    w, d, h = 0.15, 0.105, 0.05
    compact_box("basspresence", rgb("262c35"), w, d, h,
                [(-0.055 + i * 0.022, 0.08, 0.0085 if i == 2 else 0.0068, knob_black) for i in range(6)] +
                [(-0.055 + i * 0.022, 0.05, 0.0062, knob_black) for i in range(4)], foot=False, lamp=False)
    box("stripe", (w - 0.012, 0.002, 0.007), (PX, -0.0006, h * 0.66), mat("cream stripe", rgb("f3ead3"), 0.4))   # on the front face: the camera sees it
    cyl("foot nut", 0.009, 0.006, (PX + 0.05, 0.03, h + 0.003), chrome)
    cyl("foot", 0.006, 0.016, (PX + 0.05, 0.03, h + 0.014), chrome, bevel=0.002)
    cyl("lamp", 0.004, 0.003, (PX + 0.05, 0.055, h + 0.0015), led_on)
def p_bluebox90():   # the Blue Box + Phase 90: one deep-blue box, octave sliders across its back, two knobs, three footswitches
    w, d, h = 0.15, 0.1, 0.05
    compact_box("bluebox90", rgb("2f5fa8"), w, d, h, [(0.028, 0.07, 0.0085, knob_black), (0.052, 0.07, 0.0085, knob_black)], foot=False)
    for i in range(5):
        box(f"slot {i}", (0.004, 0.034, 0.002), (PX - 0.06 + i * 0.016, 0.07, h + 0.001), black)
        box(f"slider {i}", (0.01, 0.008, 0.008), (PX - 0.06 + i * 0.016, 0.062 + (i % 2) * 0.012, h + 0.004), chrome, bevel=0.0015)
    for i, x in enumerate((-0.045, 0.0, 0.045)):
        cyl(f"foot nut {i}", 0.008, 0.006, (PX + x, 0.026, h + 0.003), chrome)
        cyl(f"foot {i}", 0.0055, 0.015, (PX + x, 0.026, h + 0.013), chrome, bevel=0.002)

def p_microamp():   # the Micro Amp (2026-11-25), in its own window's look: a small cream box, one black knob at the back,
    # the red light in the middle, the chrome footswitch at the front
    w, d, h = 0.066, 0.114, 0.048
    compact_box("microamp", rgb("f3e3b6"), w, d, h, [(0.0, d - 0.022, 0.0105, knob_black)], foot=False, lamp=False)
    cyl("foot nut", 0.009, 0.006, (PX, 0.022, h + 0.003), chrome)
    cyl("foot", 0.006, 0.016, (PX, 0.022, h + 0.014), chrome, bevel=0.002)
    cyl("lamp", 0.004, 0.003, (PX, 0.066, h + 0.0015), led_on)   # behind the footswitch it would hide from the camera

# the board's pedals by their own codes (src/frostcab.hpp kBoard; the window finds each picture by the pedal's subtype)
PEDALS = [("BsMk", p_bassmaker), ("BsPr", p_basspresence), ("FWah", p_wah), ("Octv", p_octavia), ("BBP9", p_bluebox90), ("FzFc", p_fuzzface), ("MAmp", p_microamp), ("TS80", p_tubescreamer), ("DS1c", p_ds1),
          ("UVib", p_univibe), ("PH3s", p_ph3), ("CE2c", p_ce2), ("TpEc", p_tapeecho), ("SpRv", p_springreverb)]
for code, f in PEDALS:
    CUR[0] = f"pedal-{code}"; f()

# ------------------------------------------------------------------ the floors that catch the shadows
CUR[0] = "floor"
box("stage floor", (8, 8, 0.01), (0, 2.0, -0.005), mat("floor", rgb("553322"), 0.8))
box("pedal floor", (2, 2, 0.01), (PX, 0.5, -0.005), mat("floor", rgb("553322"), 0.8))

# ------------------------------------------------------------------ cameras: the stack, and the pedals (closer, more from above)
def camera(name, loc, look, lens, shift=(0, 0)):
    d = bpy.data.cameras.new(name); d.lens = lens; d.sensor_width = 36; d.sensor_fit = 'HORIZONTAL'; d.clip_end = 60
    d.shift_x, d.shift_y = shift
    o = bpy.data.objects.new(name, d); sc.collection.objects.link(o); o.location = Vector(loc)
    o.rotation_euler = (Vector(look) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler(); return o
STACK_CAM = camera("stack cam", (0, -5.2, 1.25), (0, 0, 0.55), 49, (0, -0.07))
PEDAL_CAM = camera("pedal cam", (PX, -3.31, 2.25), (PX, 0.05, 0.02), 85, (0, -0.09))
sc.render.resolution_x, sc.render.resolution_y = W * 2, H * 2
bpy.context.view_layer.update()

def to_pt(cam, pw):
    v = world_to_camera_view(sc, cam, Vector(pw)); return (v.x * W, (1 - v.y) * H)
def rect_of(cam, name):
    pts = [to_pt(cam, o.matrix_world @ Vector(v)) for o in COLL[name].objects if o.type == 'MESH' for v in o.bound_box]
    return [min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts)]
MARGIN = 26
def crop_of(r):
    return [max(0, math.floor(r[0] - MARGIN)), max(0, math.floor(r[1] - MARGIN * 0.5)), min(W, math.ceil(r[2] + MARGIN * 1.4)), min(H, math.ceil(r[3] + MARGIN * 0.8))]

layout = {"W": W, "H": H, "cabs": [], "heads": [], "pedals": []}
for k, key in enumerate(CABS):
    r = rect_of(STACK_CAM, f"cab-{k}"); layout["cabs"].append({"key": key, "hit": r, "crop": crop_of(r)})
for j, key in enumerate(HEADS):
    row = []
    for k in range(len(SEATS)):
        r = rect_of(STACK_CAM, f"head-{j}-{k}"); row.append({"hit": r, "crop": crop_of(r)})
    layout["heads"].append({"key": key, "on": row})
anchor = to_pt(PEDAL_CAM, (PX, 0, 0))
for code, _ in PEDALS:
    r = rect_of(PEDAL_CAM, f"pedal-{code}")
    layout["pedals"].append({"code": code, "hit": r, "crop": crop_of(r)})
layout["pedalAnchor"] = anchor
layout["floorY"] = to_pt(STACK_CAM, (0, 0, 0))[1]
json.dump(layout, open(os.path.join(OUT, "layout.json"), "w"), indent=1)
print("LAYOUT", json.dumps({"cab0": layout["cabs"][0]["hit"], "rot": layout["cabs"][5]["hit"], "head0on5": layout["heads"][0]["on"][5]["hit"],
                            "pedal": layout["pedals"][2]["hit"], "anchor": anchor, "floorY": layout["floorY"]}))
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "cab.blend"))
if "--layout-only" in argv:
    sys.exit(0)

# ------------------------------------------------------------------ light: a warm key from the front left, a cool rim
world = bpy.data.worlds.new("stage"); sc.world = world; world.use_nodes = True
world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.03, 0.025, 0.03, 1)
def area(name, loc, look, size, power, color):
    l = bpy.data.lights.new(name, 'AREA'); l.size = size; l.energy = power; l.color = color
    o = bpy.data.objects.new(name, l); sc.collection.objects.link(o); o.location = loc
    o.rotation_euler = (Vector(look) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler(); o.visible_camera = False
    return o
for ox in (0.0, PX):
    s = 1.0 if ox == 0 else 0.35
    area(f"key {ox}", (ox - 2.0 * s, -2.6 * s, 2.8 * s), (ox, 0.1, 0.4 * s), 2.4 * s, 230 * s * s, (1.0, 0.86, 0.74))
    area(f"fill {ox}", (ox + 2.2 * s, -2.4 * s, 1.4 * s), (ox, 0.1, 0.5 * s), 2.5 * s, 60 * s * s, (0.8, 0.85, 1.0))
    area(f"top {ox}", (ox, -0.4 * s, 3.2 * s), (ox, 0.2, 0.3 * s), 2.5 * s, 80 * s * s, (1.0, 0.95, 0.9))
    area(f"rim {ox}", (ox + 0.8 * s, 1.8 * s, 2.2 * s), (ox, 0.1, 0.5 * s), 1.5 * s, 110 * s * s, (1.0, 0.8, 0.6))

sc.render.engine = 'CYCLES'
try:
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = 'METAL'; prefs.get_devices()
    for dv in prefs.devices: dv.use = True
    sc.cycles.device = 'GPU'
except Exception as e:
    print("GPU not available:", e)
sc.cycles.samples = SAMPLES; sc.cycles.use_denoising = True; sc.cycles.seed = 5
sc.view_settings.view_transform = 'AgX'
try: sc.view_settings.look = 'AgX - Punchy'
except Exception: pass
sc.render.image_settings.file_format = 'PNG'; sc.render.image_settings.color_mode = 'RGBA'
sc.render.film_transparent = True

def show(names, catchers=()):
    """render only these collections; `catchers` are shown as shadow catchers (the floor, the cab under a head)"""
    for n, c in COLL.items():
        c.hide_render = n not in names and n not in catchers
        for o in c.objects:
            o.is_shadow_catcher = n in catchers
def render_to(path, crop):
    sc.render.use_border = True; sc.render.use_crop_to_border = True
    sc.render.border_min_x, sc.render.border_max_x = crop[0] / W, crop[2] / W
    sc.render.border_min_y, sc.render.border_max_y = 1 - crop[3] / H, 1 - crop[1] / H
    sc.render.filepath = path; bpy.ops.render.render(write_still=True)

if "--preview" in argv:   # the biggest stack and three pedals in one frame, for checking the framing
    sc.camera = STACK_CAM; sc.render.use_border = False; sc.render.film_transparent = False
    show(["cab-5", "head-0-5", "floor"]); sc.render.filepath = os.path.join(OUT, "preview-stack.png"); bpy.ops.render.render(write_still=True)
    sys.exit(0)

sc.camera = STACK_CAM
for k in range(len(CABS)):
    if want("cabs", f"cab-{k}"):
        show([f"cab-{k}"], ["floor"]); render_to(os.path.join(OUT, f"cab-{k}.png"), layout["cabs"][k]["crop"])
for j in range(len(HEADS)):
    for k in range(len(SEATS)):
        if want("heads", f"head-{j}-{k}"):
            under = ["floor"] + ([f"cab-{k}"] if k < len(CABS) else [])
            show([f"head-{j}-{k}"], under); render_to(os.path.join(OUT, f"head-{j}-{k}.png"), layout["heads"][j]["on"][k]["crop"])
sc.camera = PEDAL_CAM
for i, (code, _) in enumerate(PEDALS):
    if want("pedals", f"pedal-{code}"):
        show([f"pedal-{code}"], ["floor"]); render_to(os.path.join(OUT, f"pedal-{code}.png"), layout["pedals"][i]["crop"])
print("DONE", OUT)
