# LOOK AT ME's window, v2 (2026-11-23, his word: "it looks nothing like its concepts"). Built to match his pick,
# concept/ai/trunk-iced.png, part for part:
#   - the whole rear of a candy-red car, seen from behind and a little above, standing in a dark grey room with smoke
#     rising behind it (v1 was a flat front-on red box under a night sky with coloured lights);
#   - the lid up, a stamped inner panel, an iced lip with icicles and a ducktail, two small lamps on its top corners;
#   - two subs with thick glittering iced rims, dark cones and glitter dust caps, a chain from each cap down to one
#     pendant in a V (v1: one chain sagging between them);
#   - LOOK AT ME in glittering ice letters with icicles, standing in the trunk opening (v1: on the lid);
#   - in the trunk: a stack of frosted CDs on the left and an iced chrome car amp whose dark grooved face carries the
#     controls (the window draws them: knobs, the CD's track list on a little screen);
#   - caged chrome tail lights, an iced bumper with a licence plate (the window draws PLAYS on it).
#
#   /Applications/Blender.app/Contents/MacOS/Blender -b -P art/trunk/build_trunk.py -- art/trunk/out [samples] [--layout-only] [--no-cones] [--preview]
#
# Writes (2x for a Retina screen; the window is 1344 x 800 points): backdrop.png, cone-0..5.png, knob.png (one knob,
# transparent, drawn per control by the window), layout.json, trunk.blend. Primitives only: no downloaded models.
import bpy, math, json, os, sys, random
from mathutils import Vector, Quaternion, Matrix
from bpy_extras.object_utils import world_to_camera_view

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
pos = [a for a in argv if not a.startswith("--")]
OUT = os.path.abspath(pos[0] if pos else "art/trunk/out")
SAMPLES = int(pos[1]) if len(pos) > 1 else 128
PREVIEW = "--preview" in sys.argv          # half size, few samples: for laying things out
os.makedirs(OUT, exist_ok=True)
W, H = 1344, 800
N_CONE = 6

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene

# ------------------------------------------------------------------ materials
def mat(name, **k):
    m = bpy.data.materials.new(name); m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    for key, v in k.items():
        p.inputs[key].default_value = v
    return m

def glitter(name, light=0.78, dark=0.10, scale=170.0, metal=0.75, bump=1.0, dist=0.006):
    """the concept's ice: a crust of tiny crystals, each its own brightness, tilt and shine, so it sparkles white and grey"""
    m = mat(name, **{"Metallic": metal, "Coat Weight": 0.5, "Coat Roughness": 0.04})
    nt = m.node_tree; p = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    vor = nt.nodes.new("ShaderNodeTexVoronoi"); vor.inputs["Scale"].default_value = scale
    nt.links.new(tc.outputs["Object"], vor.inputs["Vector"])
    sep = nt.nodes.new("ShaderNodeSeparateColor"); nt.links.new(vor.outputs["Color"], sep.inputs["Color"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")              # most crystals light, some dark: the grey-white speckle
    ramp.color_ramp.elements[0].position = 0.18; ramp.color_ramp.elements[0].color = (dark, dark, dark * 1.05, 1)
    ramp.color_ramp.elements[1].position = 0.55; ramp.color_ramp.elements[1].color = (light, light, light * 1.04, 1)
    nt.links.new(sep.outputs["Red"], ramp.inputs["Fac"]); nt.links.new(ramp.outputs["Color"], p.inputs["Base Color"])
    rng = nt.nodes.new("ShaderNodeMapRange"); rng.inputs["To Min"].default_value = 0.02; rng.inputs["To Max"].default_value = 0.5
    nt.links.new(sep.outputs["Green"], rng.inputs["Value"]); nt.links.new(rng.outputs["Result"], p.inputs["Roughness"])
    b = nt.nodes.new("ShaderNodeBump"); b.inputs["Strength"].default_value = bump; b.inputs["Distance"].default_value = dist
    nt.links.new(vor.outputs["Distance"], b.inputs["Height"]); nt.links.new(b.outputs["Normal"], p.inputs["Normal"])
    return m

def flakes(m, scale=2600.0, strength=0.08):
    nt = m.node_tree; p = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord"); vor = nt.nodes.new("ShaderNodeTexVoronoi"); vor.inputs["Scale"].default_value = scale
    nt.links.new(tc.outputs["Object"], vor.inputs["Vector"])
    b = nt.nodes.new("ShaderNodeBump"); b.inputs["Strength"].default_value = strength; b.inputs["Distance"].default_value = 0.0005
    nt.links.new(vor.outputs["Distance"], b.inputs["Height"]); nt.links.new(b.outputs["Normal"], p.inputs["Normal"])

paint = mat("candy red", **{"Base Color": (0.36, 0.006, 0.014, 1), "Metallic": 0.5, "Roughness": 0.22, "Coat Weight": 1.0, "Coat Roughness": 0.02})
paint_in = mat("lid inside", **{"Base Color": (0.10, 0.001, 0.004, 1), "Metallic": 0.45, "Roughness": 0.26, "Coat Weight": 1.0, "Coat Roughness": 0.03})
flakes(paint); flakes(paint_in)
ice = glitter("iced", light=0.62, dark=0.05)
ice_big = glitter("iced bumper", light=0.19, dark=0.015, scale=150.0, metal=0.6)
ice_title = glitter("iced title", light=0.70, dark=0.07, scale=260.0)
chrome = mat("chrome", **{"Base Color": (0.92, 0.92, 0.94, 1), "Metallic": 1.0, "Roughness": 0.06})
icicle = mat("icicle", **{"Base Color": (0.88, 0.94, 1.0, 1), "Transmission Weight": 0.85, "Roughness": 0.1, "IOR": 1.31, "Coat Weight": 0.4})
carpet = mat("carpet", **{"Base Color": (0.012, 0.012, 0.014, 1), "Roughness": 1.0})
cn = carpet.node_tree; ns = cn.nodes.new("ShaderNodeTexNoise"); ns.inputs["Scale"].default_value = 900
bp = cn.nodes.new("ShaderNodeBump"); bp.inputs["Strength"].default_value = 0.3
cn.links.new(ns.outputs["Fac"], bp.inputs["Height"]); cn.links.new(bp.outputs["Normal"], cn.nodes["Principled BSDF"].inputs["Normal"])
cone_m = mat("cone paper", **{"Base Color": (0.010, 0.010, 0.011, 1), "Roughness": 0.5, "Coat Weight": 0.2, "Coat Roughness": 0.2})
rubber = mat("surround", **{"Base Color": (0.015, 0.015, 0.016, 1), "Roughness": 0.4, "Coat Weight": 0.3})
lens = mat("tail lens", **{"Base Color": (0.30, 0.0, 0.004, 1), "Roughness": 0.15, "Coat Weight": 1.0,
                          "Emission Color": (1, 0.03, 0.02, 1), "Emission Strength": 0.35})
plate_m = mat("plate", **{"Base Color": (0.02, 0.02, 0.024, 1), "Roughness": 0.6})
amp_face = mat("amp face", **{"Base Color": (0.016, 0.017, 0.020, 1), "Metallic": 0.4, "Roughness": 0.55})
af = amp_face.node_tree; wv = af.nodes.new("ShaderNodeTexWave"); wv.wave_type = 'BANDS'; wv.bands_direction = 'Z'
wv.inputs["Scale"].default_value = 70.0; wtc = af.nodes.new("ShaderNodeTexCoord"); af.links.new(wtc.outputs["Object"], wv.inputs["Vector"])
wb = af.nodes.new("ShaderNodeBump"); wb.inputs["Strength"].default_value = 0.35; af.links.new(wv.outputs["Fac"], wb.inputs["Height"])
af.links.new(wb.outputs["Normal"], af.nodes["Principled BSDF"].inputs["Normal"])
cd_m = glitter("frosted cd", light=0.55, dark=0.10, scale=320.0, metal=0.9, bump=0.6)
cd_hole = mat("cd hole", **{"Base Color": (0.02, 0.02, 0.02, 1), "Roughness": 0.6})
backdrop_m = mat("room", **{"Base Color": (0.06, 0.06, 0.062, 1), "Roughness": 0.9})

def put(o, m):
    o.data.materials.clear(); o.data.materials.append(m); return o

def box(name, size, loc, m, bevel=0.0, rot=(0, 0, 0), seg=4):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc, rotation=rot)
    o = bpy.context.object; o.name = name; o.scale = size
    bpy.ops.object.transform_apply(scale=True)
    if bevel > 0:
        b = o.modifiers.new("bevel", "BEVEL"); b.width = bevel; b.segments = seg; b.harden_normals = True
        bpy.ops.object.shade_smooth()
    return put(o, m)

def torus(name, R, r, loc, rot, m, seg=96):
    bpy.ops.mesh.primitive_torus_add(major_radius=R, minor_radius=r, major_segments=seg, minor_segments=24, location=loc, rotation=rot)
    o = bpy.context.object; o.name = name; bpy.ops.object.shade_smooth(); return put(o, m)

def cyl(name, r, depth, loc, rot, m, verts=64):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=depth, location=loc, rotation=rot)
    o = bpy.context.object; o.name = name; bpy.ops.object.shade_smooth(); return put(o, m)

def icicles(n, x0, x1, y, z, rmin, rmax, lmin, lmax, seed, parent=None, m=None):
    random.seed(seed)
    for k in range(n):
        x = x0 + (x1 - x0) * (k + random.uniform(0.2, 0.8)) / n
        L = lmin + (lmax - lmin) * random.random() ** 1.6
        r = rmin + (rmax - rmin) * random.random()
        bpy.ops.mesh.primitive_cone_add(vertices=10, radius1=r, radius2=0.0, depth=L, location=(x, y, z - L / 2), rotation=(math.pi, 0, 0))
        o = bpy.context.object; bpy.ops.object.shade_smooth(); put(o, m or icicle)
        if parent: o.parent = parent

# ------------------------------------------------------------------ the car's rear (x across, y away from the camera, z up)
OPEN_W = 5.1            # the trunk opening, side to side (the concept's lid is three quarters of the car's width)
QX = OPEN_W / 2
QW = 0.78               # each quarter panel's width
SILL_Z = 0.50           # the lip you lift things over: low, so the amp shows over it
FLOOR_Z = 0.16
BODY_TOP = 1.28
for s in (-1, 1):
    # the quarter panels: rounded hips that carry the tail lights, up to the lid's hinge line
    box(f"quarter {s}", (QW, 3.8, BODY_TOP - 0.22), (s * (QX + QW / 2), 1.8, 0.22 + (BODY_TOP - 0.22) / 2), paint, bevel=0.34, seg=10)
    # caged tail lights: a tall rounded red lens in an iced frame, four iced bars across it
    TX, TZ0, TZ1 = s * (QX + QW / 2), 0.40, 1.06
    box(f"tail frame {s}", (QW - 0.16, 0.10, TZ1 - TZ0 + 0.14), (TX, -0.14, (TZ0 + TZ1) / 2), ice, bevel=0.1, seg=8)
    box(f"tail lens {s}", (QW - 0.30, 0.10, TZ1 - TZ0), (TX, -0.18, (TZ0 + TZ1) / 2), lens, bevel=0.08, seg=8)
    for k in range(4):
        box(f"tail bar {s} {k}", (QW - 0.20, 0.08, 0.04), (TX, -0.25, TZ0 + 0.12 + k * (TZ1 - TZ0 - 0.24) / 3), ice, bevel=0.018)
box("rear panel", (OPEN_W + 0.2, 0.36, 0.12), (0, 0.04, SILL_Z - 0.06), paint, bevel=0.05, seg=6)
box("sill", (OPEN_W + 0.05, 0.16, 0.07), (0, 0.12, SILL_Z), paint, bevel=0.03)
# the bumper: a big dark iced bar wrapping the back, a dark plate recess in its middle
box("bumper", (OPEN_W + 2 * QW + 0.5, 0.7, 0.62), (0, -0.36, 0.20), ice_big, bevel=0.26, seg=10)
box("plate", (1.2, 0.05, 0.36), (0, -0.70, 0.22), plate_m, bevel=0.03)
# the trunk itself: carpet floor, walls, the back
box("floor", (OPEN_W, 3.0, 0.05), (0, 1.6, FLOOR_Z), carpet)
box("back wall", (OPEN_W, 0.05, 1.0), (0, 3.05, FLOOR_Z + 0.5), carpet)
for s in (-1, 1):
    box(f"side wall {s}", (0.05, 3.0, 0.85), (s * (QX - 0.02), 1.6, FLOOR_Z + 0.42), carpet)
box("deck", (OPEN_W + 0.9, 0.55, 0.16), (0, 3.35, BODY_TOP + 0.02), paint, bevel=0.06)

# ------------------------------------------------------------------ the lid: up and leaning back toward the camera's eye
LID_W, LID_H = 5.0, 2.3
lid = bpy.data.objects.new("lid", None); sc.collection.objects.link(lid)
lid.location = (0, 3.2, BODY_TOP + 0.08); lid.rotation_euler = (math.radians(-10), 0, 0)
def on_lid(o):
    o.parent = lid; return o
FACE_Y = -0.08
on_lid(box("lid shell", (LID_W, 0.16, LID_H), (0, 0, LID_H / 2), paint, bevel=0.14, seg=8))
on_lid(box("lid inner", (LID_W - 0.32, 0.05, LID_H - 0.36), (0, FACE_Y - 0.01, LID_H / 2 + 0.02), paint_in, bevel=0.12, seg=8))
for s in (-1, 1):   # the stamped bays the subs sit in, and the rib between them
    on_lid(box(f"bay {s}", (1.9, 0.04, 1.8), (s * 1.24, FACE_Y - 0.05, 1.24), paint_in, bevel=0.2, seg=8))
on_lid(box("rib", (0.42, 0.08, 1.5), (0, FACE_Y - 0.06, 1.24), paint_in, bevel=0.12, seg=6))
on_lid(box("badge", (0.18, 0.02, 0.1), (0, FACE_Y - 0.11, 2.08), chrome, bevel=0.01))
# the iced lip on top with a ducktail, icicles off it, two little lamps on its corners
on_lid(box("lip", (LID_W + 0.2, 0.34, 0.16), (0, -0.06, LID_H + 0.02), ice, bevel=0.07, seg=6))
on_lid(box("ducktail", (LID_W * 0.42, 0.28, 0.14), (0, 0.02, LID_H + 0.14), ice, bevel=0.06, seg=6))
for s in (-1, 1):
    on_lid(box(f"top lamp {s} a", (0.2, 0.06, 0.08), (s * (LID_W / 2 - 0.42), -0.25, LID_H + 0.02), lens, bevel=0.015))
    on_lid(box(f"top lamp {s} b", (0.2, 0.06, 0.08), (s * (LID_W / 2 - 0.16), -0.25, LID_H + 0.02), lens, bevel=0.015))
    # iced side edges, frosting down the lid
    on_lid(box(f"lid edge {s}", (0.09, 0.2, LID_H - 0.1), (s * (LID_W / 2 + 0.02), -0.02, LID_H / 2 - 0.02), ice, bevel=0.04))
icicles(48, -LID_W / 2 - 0.05, LID_W / 2 + 0.05, -0.24, LID_H - 0.06, 0.016, 0.03, 0.06, 0.24, 7, parent=lid)

SUB_X, SUB_Z, SUB_R = 1.24, 1.28, 0.74    # the ring's centre line
RING_r = 0.12                             # how thick the iced rim is
R1, R2, DEPTH = SUB_R - RING_r - 0.06, 0.17, 0.20
CONE_Y = FACE_Y - 0.05 - DEPTH / 2
FRONT_Y = FACE_Y - 0.05 - DEPTH
MAX_E = 0.08
cones = []
for s in (-1, 1):
    cx = s * SUB_X
    on_lid(cyl(f"basket {s}", SUB_R - 0.02, 0.06, (cx, FACE_Y - 0.05, SUB_Z), (math.pi / 2, 0, 0), cone_m))
    on_lid(torus(f"sub ring {s}", SUB_R, RING_r, (cx, FRONT_Y - 0.03, SUB_Z), (math.pi / 2, 0, 0), ice))
    on_lid(torus(f"surround {s}", R1 + 0.03, 0.04, (cx, FRONT_Y + 0.01, SUB_Z), (math.pi / 2, 0, 0), rubber))
    bpy.ops.mesh.primitive_cone_add(vertices=128, radius1=R1, radius2=R2, depth=DEPTH, end_fill_type='NOTHING',
                                    location=(cx, CONE_Y, SUB_Z), rotation=(-math.pi / 2, 0, 0))
    cone = bpy.context.object; cone.name = f"cone {s}"; bpy.ops.object.shade_smooth(); put(cone, cone_m); on_lid(cone)
    cone["z0"] = [v.co.z for v in cone.data.vertices]
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=24, radius=R2 + 0.02, location=(cx, FACE_Y - 0.06 - 0.04, SUB_Z))
    cap = bpy.context.object; cap.name = f"dust cap {s}"; cap.scale = (1, 0.55, 1); bpy.ops.object.shade_smooth(); put(cap, ice); on_lid(cap)
    for k in range(8):
        a = k * math.pi / 4 + math.pi / 8
        on_lid(cyl(f"bolt {s} {k}", 0.022, 0.03, (cx + math.cos(a) * SUB_R, FRONT_Y - 0.13, SUB_Z + math.sin(a) * SUB_R), (math.pi / 2, 0, 0), chrome, verts=12))
    cones.append((cone, cap, cx))

def set_excursion(e):
    for cone, cap, cx in cones:
        cap.location.y = FACE_Y - 0.10 - e
        z0 = cone["z0"]
        for v in cone.data.vertices:
            rr = math.hypot(v.co.x, v.co.y)
            t = max(0.0, min(1.0, (R1 - rr) / (R1 - R2)))
            v.co.z = z0[v.index] - e * t
        cone.data.update()

# the chain: from each dust cap down and in to one pendant, a V over the title
PEND_Z = 0.12
def chain(a, b, n, tag):
    pts = [a.lerp(b, k / n) for k in range(n + 1)]
    sag = 0.05
    for k in range(n + 1):
        u = k / n; pts[k] = pts[k] - Vector((0, 0, sag * 4 * u * (1 - u)))
    for k in range(n):
        p, q = pts[k], pts[k + 1]
        bpy.ops.mesh.primitive_torus_add(major_radius=0.03, minor_radius=0.0095, major_segments=16, minor_segments=8, location=(p + q) / 2)
        l = bpy.context.object; put(l, ice_title); on_lid(l); bpy.ops.object.shade_smooth()
        rq = (q - p).normalized().to_track_quat('X', 'Y')
        if k % 2: rq = rq @ Quaternion((1, 0, 0), math.pi / 2)
        l.rotation_mode = 'QUATERNION'; l.rotation_quaternion = rq; l.scale = (1.45, 1.0, 1.0)
pend = Vector((0, FRONT_Y - 0.16, PEND_Z))
for s in (-1, 1):
    chain(Vector((s * SUB_X - s * 0.05, FRONT_Y - 0.16, SUB_Z - 0.06)), pend + Vector((s * 0.06, 0, 0.05)), 30, s)
on_lid(torus("pendant ring", 0.07, 0.02, pend, (math.pi / 2, 0, 0), ice_title))
bpy.ops.mesh.primitive_cone_add(vertices=4, radius1=0.09, radius2=0, depth=0.16, location=pend - Vector((0, 0, 0.14)), rotation=(math.pi, 0, math.pi / 4))
put(bpy.context.object, ice_title); on_lid(bpy.context.object)

# struts holding the lid: chrome arms from the trunk sides
for s in (-1, 1):
    a = Vector((s * (QX - 0.15), 2.6, FLOOR_Z + 0.5)); b = lid.matrix_world @ Vector((s * (LID_W / 2 - 0.25), -0.1, 0.9))
    bpy.context.view_layer.update(); b = lid.matrix_world @ Vector((s * (LID_W / 2 - 0.25), -0.1, 0.9))
    mid = (a + b) / 2; d = b - a
    o = cyl(f"strut {s}", 0.03, d.length, mid, (0, 0, 0), chrome, verts=16)
    o.rotation_mode = 'QUATERNION'; o.rotation_quaternion = d.normalized().to_track_quat('Z', 'Y')

# ------------------------------------------------------------------ camera: from behind the car and a little above it
cam_d = bpy.data.cameras.new("cam"); cam_d.lens = 50; cam_d.sensor_fit = 'HORIZONTAL'; cam_d.sensor_width = 36; cam_d.clip_end = 80
cam = bpy.data.objects.new("cam", cam_d); sc.collection.objects.link(cam); sc.camera = cam
CAM_LOC = Vector((0, -11.6, 6.3)); AIM = Vector((0, 1.9, 1.25))
cam.location = CAM_LOC
cam.rotation_mode = 'QUATERNION'; cam.rotation_quaternion = (AIM - CAM_LOC).to_track_quat('-Z', 'Y')
sc.render.resolution_x, sc.render.resolution_y = (W, H) if PREVIEW else (W * 2, H * 2)
cam_d.shift_y = 0.0
bpy.context.view_layer.update()
FWD = (AIM - CAM_LOC).normalized()
CAM_R = cam.matrix_world.to_3x3()

def to_pt(pw):
    v = world_to_camera_view(sc, cam, Vector(pw))
    return (v.x * W, (1 - v.y) * H)

def world_at(px, py, along):
    """the world point that lands on window point (px, py), `along` metres in front of the camera (along its axis)"""
    fr = cam_d.view_frame(scene=sc)            # top-right, bottom-right, bottom-left, top-left, camera-local
    u, v = px / W, py / H
    top = fr[3].lerp(fr[0], u); bot = fr[2].lerp(fr[1], u); loc = top.lerp(bot, v)
    d = CAM_R @ loc
    return cam.location + d * (along / d.dot(FWD))

def facing_box(name, rect, along, depth, m, bevel=0.0, back=0.0):
    """a box whose front face fills the window rect exactly, square to the camera, `back` pushes it away"""
    c0 = world_at(rect[0], rect[1], along); c1 = world_at(rect[2], rect[1], along); c2 = world_at(rect[0], rect[3], along)
    w = (c1 - c0).length; h = (c2 - c0).length; ctr = (world_at(rect[0], rect[1], along) + world_at(rect[2], rect[3], along)) / 2
    bpy.ops.mesh.primitive_cube_add(size=1, location=ctr + FWD * (depth / 2 + back))
    o = bpy.context.object; o.name = name; o.scale = (w, h, depth); bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    o.rotation_mode = 'QUATERNION'; o.rotation_quaternion = cam.rotation_quaternion
    if bevel > 0:
        b = o.modifiers.new("bevel", "BEVEL"); b.width = bevel; b.segments = 4; b.harden_normals = True; bpy.ops.object.shade_smooth()
    return put(o, m), w, h, ctr

# ------------------------------------------------------------------ the title: iced letters standing in the trunk opening
bpy.ops.object.text_add()
title = bpy.context.object; title.name = "title"
title.data.body = "LOOK AT ME"
title.data.font = bpy.data.fonts.load("/System/Library/Fonts/Supplemental/Impact.ttf")
title.data.size = 0.80; title.data.extrude = 0.06; title.data.bevel_depth = 0.016; title.data.space_character = 1.04; title.data.space_word = 1.7
title.data.align_x = 'CENTER'; title.data.align_y = 'CENTER'
put(title, ice_title)
TITLE_AT = (672, 352)                      # the title's middle, in window points
title_along = (Vector((0, 2.2, 1.6)) - CAM_LOC).dot(FWD)
title.location = world_at(*TITLE_AT, title_along)
title.rotation_mode = 'QUATERNION'; title.rotation_quaternion = cam.rotation_quaternion
bpy.context.view_layer.update()
loc_bb = [Vector(v) for v in title.bound_box]
tx0, tx1 = min(v.x for v in loc_bb), max(v.x for v in loc_bb); ty0 = min(v.y for v in loc_bb)
random.seed(11)
for k in range(46):                        # icicles under the letters, in the text's own frame
    x = tx0 + 0.04 + (tx1 - tx0 - 0.08) * (k + random.uniform(0.2, 0.8)) / 46
    L = 0.04 + 0.13 * random.random() ** 1.5
    bpy.ops.mesh.primitive_cone_add(vertices=8, radius1=0.016, radius2=0.0, depth=L, location=(x, ty0 + 0.03 - L / 2, 0.03), rotation=(math.pi / 2, 0, 0))
    o = bpy.context.object; put(o, icicle); bpy.ops.object.shade_smooth(); o.parent = title

# ------------------------------------------------------------------ in the trunk: the amp and the CD stack
AMP_RECT = (494, 410, 1012, 570)           # its face, in window points (the window draws the controls on it)
amp_along = (Vector((0.3, 0.55, 0.62)) - CAM_LOC).dot(FWD)
facing_box("amp face", AMP_RECT, amp_along, 0.03, amp_face)
pad = 12
facing_box("amp trim", (AMP_RECT[0] - pad, AMP_RECT[1] - pad, AMP_RECT[2] + pad, AMP_RECT[3] + pad), amp_along, 0.08, ice, bevel=0.045, back=0.01)
facing_box("amp body", (AMP_RECT[0] - pad + 4, AMP_RECT[1] - pad + 4, AMP_RECT[2] + pad - 4, AMP_RECT[3] + pad - 4), amp_along, 0.9, chrome, bevel=0.03, back=0.05)
for (px, py) in ((AMP_RECT[0] - 6, AMP_RECT[1] - 6), (AMP_RECT[2] + 6, AMP_RECT[1] - 6), (AMP_RECT[0] - 6, AMP_RECT[3] + 6), (AMP_RECT[2] + 6, AMP_RECT[3] + 6)):
    p = world_at(px, py, amp_along) - FWD * 0.03
    o = cyl("amp screw", 0.028, 0.03, p, (0, 0, 0), chrome, verts=16)
    o.rotation_mode = 'QUATERNION'; o.rotation_quaternion = cam.rotation_quaternion
# the CD stack: five thick frosted discs, one per shelf, lying flat on an iced CD changer that lifts them over the
# trunk's lip (v2's first stack stood on the floor and its lower discs hid behind the lip)
CD_N = 5
RISER_TOP = SILL_Z + 0.10
cd_c = Vector((-QX + 0.60, 1.0, RISER_TOP))
CD_R, CD_T = 0.46, 0.13
box("cd changer", (2 * CD_R + 0.12, 2 * CD_R + 0.12, RISER_TOP - FLOOR_Z), (cd_c.x, cd_c.y, FLOOR_Z + (RISER_TOP - FLOOR_Z) / 2), chrome, bevel=0.04)
box("cd changer trim", (2 * CD_R + 0.16, 2 * CD_R + 0.16, 0.06), (cd_c.x, cd_c.y, RISER_TOP - 0.03), ice, bevel=0.025)
cd_objs = []
for k in range(CD_N):
    z = cd_c.z + CD_T / 2 + k * (CD_T + 0.004)
    rz = 0.0
    o = cyl(f"cd {k}", CD_R, CD_T, (cd_c.x + random.uniform(-0.01, 0.01), cd_c.y, z), (0, 0, rz), cd_m, verts=96)
    cd_objs.append(o)
    cyl(f"cd hole {k}", 0.085, CD_T + 0.004, (cd_c.x, cd_c.y, z), (0, 0, 0), cd_hole, verts=32)
cyl("spindle", 0.07, CD_N * (CD_T + 0.004) + 0.12, (cd_c.x, cd_c.y, cd_c.z + CD_N * (CD_T + 0.004) / 2 + 0.04), (0, 0, 0), chrome, verts=24)

# ------------------------------------------------------------------ smoke behind the lid, a little mist in the trunk
def smoke(name, loc, size, density, scale=1.6, seed=0.0):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object; o.name = name; o.scale = size; bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree
    for n in list(nt.nodes):
        if n.type != 'OUTPUT_MATERIAL': nt.nodes.remove(n)
    out = [n for n in nt.nodes if n.type == 'OUTPUT_MATERIAL'][0]
    vol = nt.nodes.new("ShaderNodeVolumePrincipled"); vol.inputs["Color"].default_value = (0.85, 0.87, 0.9, 1)
    tc = nt.nodes.new("ShaderNodeTexCoord"); nz = nt.nodes.new("ShaderNodeTexNoise")
    nz.noise_dimensions = '4D'
    nz.inputs["Scale"].default_value = scale; nz.inputs["Detail"].default_value = 3.0; nz.inputs["Roughness"].default_value = 0.45; nz.inputs[1].default_value = seed   # [1] = W once it is 4D
    st = nt.nodes.new("ShaderNodeVectorMath"); st.operation = 'MULTIPLY'; st.inputs[1].default_value = (1.0, 1.0, 0.35)   # stretched up: wisps, not clouds
    nt.links.new(tc.outputs["Object"], st.inputs[0]); nt.links.new(st.outputs["Vector"], nz.inputs["Vector"])
    # the plume's shape: an egg filling the box (Generated runs 0..1 across it), thinning toward its top
    cen = nt.nodes.new("ShaderNodeVectorMath"); cen.operation = 'MULTIPLY_ADD'; cen.inputs[1].default_value = (2.3, 2.3, 1.8); cen.inputs[2].default_value = (-1.15, -1.15, -0.7)
    nt.links.new(tc.outputs["Generated"], cen.inputs[0])
    gr = nt.nodes.new("ShaderNodeTexGradient"); gr.gradient_type = 'SPHERICAL'; nt.links.new(cen.outputs["Vector"], gr.inputs["Vector"])
    mr = nt.nodes.new("ShaderNodeMapRange"); mr.inputs["From Min"].default_value = 0.42; mr.inputs["From Max"].default_value = 0.85
    nt.links.new(nz.outputs["Fac"], mr.inputs["Value"])
    mul = nt.nodes.new("ShaderNodeMath"); mul.operation = 'MULTIPLY'; nt.links.new(mr.outputs["Result"], mul.inputs[0]); nt.links.new(gr.outputs["Fac"], mul.inputs[1])
    mul2 = nt.nodes.new("ShaderNodeMath"); mul2.operation = 'MULTIPLY'; mul2.inputs[1].default_value = density
    nt.links.new(mul.outputs["Value"], mul2.inputs[0]); nt.links.new(mul2.outputs["Value"], vol.inputs["Density"])
    nt.links.new(vol.outputs["Volume"], out.inputs["Volume"])
    o.data.materials.append(m); return o
smoke("smoke left", (-3.2, 4.6, 3.6), (2.4, 1.6, 4.6), 0.75, scale=1.1, seed=1.0)
smoke("smoke right", (3.2, 4.6, 3.6), (2.4, 1.6, 4.6), 0.75, scale=1.1, seed=4.0)
smoke("trunk mist", (0.4, 2.2, 0.75), (4.6, 2.2, 0.8), 1.6, scale=1.4, seed=7.0)

# ------------------------------------------------------------------ light: a studio, soft from above, cool rims, a lamp in the trunk
world = bpy.data.worlds.new("room"); sc.world = world; world.use_nodes = True
world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.11, 0.11, 0.114, 1)
world.node_tree.nodes["Background"].inputs["Strength"].default_value = 1.0
def area(name, loc, aim, size, power, color, cam_vis=False):
    l = bpy.data.lights.new(name, 'AREA'); l.size = size; l.energy = power; l.color = color
    o = bpy.data.objects.new(name, l); sc.collection.objects.link(o); o.location = loc
    o.rotation_mode = 'QUATERNION'; o.rotation_quaternion = (Vector(aim) - Vector(loc)).to_track_quat('-Z', 'Y')
    o.visible_camera = cam_vis; return o
area("softbox above", (0, -1.5, 8.5), (0, 1.5, 1.0), 5.0, 2600, (1.0, 0.97, 0.94))
area("front fill", (0, -9, 2.5), (0, 1, 1.0), 6.0, 900, (0.92, 0.95, 1.0))
area("rim left", (-7, 2.5, 3.5), (0, 1.5, 1.2), 3.0, 900, (0.75, 0.85, 1.0))
area("rim right", (7, 2.5, 3.5), (0, 1.5, 1.2), 3.0, 900, (0.75, 0.85, 1.0))
area("lid light", (0, 0.2, 2.3), (0, 3.4, 2.4), 3.0, 120, (1.0, 0.96, 0.95))
area("trunk lamp", (0, 2.9, 1.7), (0, 0.8, 0.6), 1.6, 40, (0.8, 0.9, 1.0))
area("smoke back light", (0, 9, 4), (0, 3.6, 3.0), 6.0, 1600, (0.9, 0.93, 1.0))

# ------------------------------------------------------------------ render settings
sc.render.engine = 'CYCLES'
try:
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = 'METAL'; prefs.get_devices()
    for d in prefs.devices: d.use = True
    sc.cycles.device = 'GPU'
except Exception as e:
    print("GPU not available:", e)
sc.cycles.samples = 24 if PREVIEW else SAMPLES; sc.cycles.use_denoising = True; sc.cycles.seed = 3
sc.cycles.volume_step_rate = 2.0 if PREVIEW else 1.0
sc.view_settings.view_transform = 'AgX'; sc.view_settings.exposure = -0.7
try: sc.view_settings.look = 'AgX - Medium High Contrast'
except Exception: pass
sc.render.image_settings.file_format = 'PNG'

# ------------------------------------------------------------------ where things land, in window points
bpy.context.view_layer.update()
layout = {"W": W, "H": H}
subs = []
for cone, cap, cx in cones:
    M = lid.matrix_world
    c = to_pt(M @ Vector((cx, FRONT_Y, SUB_Z)))
    e0 = to_pt(M @ Vector((cx - R1, FRONT_Y, SUB_Z))); e1 = to_pt(M @ Vector((cx + R1, FRONT_Y, SUB_Z)))
    t0 = to_pt(M @ Vector((cx, FRONT_Y, SUB_Z + R1))); t1 = to_pt(M @ Vector((cx, FRONT_Y, SUB_Z - R1)))
    o0 = to_pt(M @ Vector((cx, FRONT_Y, SUB_Z + SUB_R + RING_r))); o1 = to_pt(M @ Vector((cx, FRONT_Y, SUB_Z - SUB_R - RING_r)))
    subs.append({"cx": (e0[0] + e1[0]) / 2, "cy": (t0[1] + t1[1]) / 2, "rx": abs(e1[0] - e0[0]) / 2, "ry": abs(t1[1] - t0[1]) / 2,
                 "outer": abs(o1[1] - o0[1]) / 2})
layout["subs"] = subs
dg = bpy.context.evaluated_depsgraph_get()
tev = title.evaluated_get(dg)
bb = [to_pt(title.matrix_world @ Vector(v)) for v in title.bound_box]
layout["title"] = [min(q[0] for q in bb), min(q[1] for q in bb), max(q[0] for q in bb), max(q[1] for q in bb)]
layout["amp"] = list(AMP_RECT)
# the five discs' front edges, top disc first, as window rects
cds = []
for k in range(CD_N):
    zc = cd_objs[CD_N - 1 - k].location.z
    fl = to_pt(Vector((cd_c.x - CD_R, cd_c.y, zc))); fr_ = to_pt(Vector((cd_c.x + CD_R, cd_c.y, zc)))
    top = to_pt(Vector((cd_c.x, cd_c.y - CD_R, zc + CD_T / 2))); bot = to_pt(Vector((cd_c.x, cd_c.y - CD_R, zc - CD_T / 2)))
    cds.append([fl[0], top[1], fr_[0], bot[1]])
layout["cds"] = cds
sb = [to_pt(Vector((cd_c.x + sx * CD_R, cd_c.y + sy * CD_R, cd_c.z + sz))) for sx in (-1, 1) for sy in (-1, 1) for sz in (0, CD_N * (CD_T + 0.004))]
layout["cdStack"] = [min(q[0] for q in sb), min(q[1] for q in sb), max(q[0] for q in sb), max(q[1] for q in sb)]
pl = [to_pt(Vector((sx * 0.6, -0.73, 0.22 + sz * 0.18))) for sx in (-1, 1) for sz in (-1, 1)]
layout["plate"] = [min(q[0] for q in pl), min(q[1] for q in pl), max(q[0] for q in pl), max(q[1] for q in pl)]
M = lid.matrix_world
lc = [to_pt(M @ Vector((sx * LID_W / 2, 0, sz))) for sx in (-1, 1) for sz in (0, LID_H)]
layout["lid"] = [min(q[0] for q in lc), min(q[1] for q in lc), max(q[0] for q in lc), max(q[1] for q in lc)]
xs = [s_["cx"] - s_["outer"] - 4 for s_ in subs] + [s_["cx"] + s_["outer"] + 4 for s_ in subs]
ys = [s_["cy"] - s_["outer"] - 4 for s_ in subs] + [s_["cy"] + s_["outer"] + 4 for s_ in subs]
crop = [math.floor(min(xs)), math.floor(min(ys)), math.ceil(max(xs)), math.ceil(max(ys))]
layout["coneCrop"] = crop
layout["coneFrames"] = N_CONE
layout["ringMid"] = SUB_R / (SUB_R + RING_r)
json.dump(layout, open(os.path.join(OUT, "layout.json"), "w"), indent=1)
print("LAYOUT", json.dumps(layout))
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "trunk.blend"))

if "--layout-only" in sys.argv:
    sys.exit(0)
set_excursion(0.0)
sc.render.filepath = os.path.join(OUT, "preview.png" if PREVIEW else "backdrop.png")
bpy.ops.render.render(write_still=True)
def render_knob():
    """one iced knob, face on, on nothing: the window draws one per control and its pointer on top"""
    ks = bpy.data.scenes.new("knob"); bpy.context.window.scene = ks
    ks.render.engine = 'CYCLES'; ks.cycles.device = sc.cycles.device; ks.cycles.samples = 96; ks.cycles.use_denoising = True
    ks.render.film_transparent = True; ks.render.resolution_x = ks.render.resolution_y = 192
    ks.view_settings.view_transform = 'AgX'; ks.view_settings.exposure = -0.4
    try: ks.view_settings.look = 'AgX - Medium High Contrast'
    except Exception: pass
    kw = bpy.data.worlds.new("knob room"); ks.world = kw; kw.use_nodes = True
    kw.node_tree.nodes["Background"].inputs["Color"].default_value = (0.05, 0.05, 0.055, 1)
    def link(o): 
        for c in o.users_collection: c.objects.unlink(o)
        ks.collection.objects.link(o); return o
    kice = glitter("knob ice", light=0.70, dark=0.06, scale=11.0, dist=0.06)
    kcap = glitter("knob cap", light=0.80, dark=0.10, scale=16.0, dist=0.05)
    link(cyl("knob skirt", 1.0, 0.5, (0, 0, 0.25), (0, 0, 0), kice, verts=96))
    link(torus("knob foot", 1.02, 0.07, (0, 0, 0.04), (0, 0, 0), chrome))
    bpy.ops.mesh.primitive_uv_sphere_add(segments=64, ring_count=32, radius=0.86, location=(0, 0, 0.5))
    cap = bpy.context.object; cap.scale = (1, 1, 0.22); bpy.ops.object.shade_smooth(); put(cap, kcap); link(cap)
    link(torus("knob rim", 0.88, 0.05, (0, 0, 0.5), (0, 0, 0), chrome))
    kc = bpy.data.cameras.new("knob cam"); kc.type = 'ORTHO'; kc.ortho_scale = 2.35
    ko = bpy.data.objects.new("knob cam", kc); ks.collection.objects.link(ko); ks.camera = ko
    ko.location = (0, -2.4, 5.6); ko.rotation_mode = 'QUATERNION'; ko.rotation_quaternion = (Vector((0, 0, 0.3)) - ko.location).to_track_quat('-Z', 'Y')
    for nm, loc, pw in (("key", (-2.5, -2.5, 6), 900), ("fill", (3, -1, 4), 250), ("top", (0, 2, 7), 300)):
        l = bpy.data.lights.new(nm, 'AREA'); l.size = 3; l.energy = pw
        lo = bpy.data.objects.new(nm, l); ks.collection.objects.link(lo); lo.location = loc
        lo.rotation_mode = 'QUATERNION'; lo.rotation_quaternion = (Vector((0, 0, 0)) - Vector(loc)).to_track_quat('-Z', 'Y')
    ks.render.filepath = os.path.join(OUT, "knob.png"); bpy.ops.render.render(write_still=True, scene=ks.name)
    bpy.context.window.scene = sc

if "--knob" in sys.argv:
    render_knob(); print("DONE", OUT); sys.exit(0)
if PREVIEW or "--no-cones" in sys.argv:
    print("DONE", OUT); sys.exit(0)

# the cones: the same frame cropped to the subs, the middle pushed out
sc.render.use_border = True; sc.render.use_crop_to_border = True
sc.render.border_min_x, sc.render.border_max_x = crop[0] / W, crop[2] / W
sc.render.border_min_y, sc.render.border_max_y = 1 - crop[3] / H, 1 - crop[1] / H
for k in range(N_CONE):
    set_excursion(MAX_E * k / (N_CONE - 1))
    sc.render.filepath = os.path.join(OUT, f"cone-{k}.png")
    bpy.ops.render.render(write_still=True)
render_knob()
print("DONE", OUT)
