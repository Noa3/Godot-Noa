"""python render_clay2.py -- <out prefix> <npz> [--views front,three,side,l45] [--ortho]"""
import bpy, sys, math
import numpy as np
from mathutils import Vector
sys.path.insert(0, '/home/user/nb')
import agelib as A
a = sys.argv[sys.argv.index("--") + 1:]
prefix, npz = a[0], a[1]
views = a[a.index("--views") + 1].split(",") if "--views" in a else ["front", "three", "side", "l45"]
ortho = "--ortho" in a
samples = int(a[a.index("--samples") + 1]) if "--samples" in a else 40
bpy.ops.wm.open_mainfile(filepath="/mnt/project-files/old-man/in/realistic_male_body.blend")
for o in list(bpy.data.objects):
    if "eye" not in o.name: bpy.data.objects.remove(o) if o.type != "MESH" or True else None
d = np.load(npz)
ob = A.build_object(bpy, "head", d["co"], d["q"], d["uv"] if "uv" in d else None)
ob.location = (-2.2643, 0, 0)
def clay(rgb, rough=0.65):
    m = bpy.data.materials.new("clay"); m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]; b.inputs["Base Color"].default_value = (*rgb, 1); b.inputs["Roughness"].default_value = rough
    return m
ob.data.materials.append(clay((0.42, 0.42, 0.42)))
for o in bpy.data.objects:
    if "eye" in o.name and o.type == "MESH":
        o.data.materials.clear(); o.data.materials.append(clay((0.55, 0.55, 0.55)))
        for m in o.modifiers:
            if m.type == "MULTIRES": m.levels = m.total_levels; m.render_levels = m.total_levels
import json, os
sh = json.load(open(npz.replace('.npz','_eyes.json'))) if os.path.exists(npz.replace('.npz','_eyes.json')) else [0,0,0]
for o in bpy.data.objects:
    if 'eye' in o.name: o.location = (o.location.x + sh[0], o.location.y + sh[1], o.location.z + sh[2])
sc = bpy.context.scene
sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.samples = samples; sc.cycles.use_denoising = True
sc.view_settings.view_transform = "Standard"
sc.render.resolution_x, sc.render.resolution_y = 640, 800
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (0.05, 0.05, 0.055, 1)
ctr = Vector((-2.2643, -0.05, 1.56))
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam); sc.camera = cam
cam.data.lens = 85
def look_at(obj, target):
    obj.rotation_euler = (target - obj.location).to_track_quat("-Z", "Y").to_euler()
def light(pos, energy, size):
    ld = bpy.data.lights.new("k", "AREA"); ld.energy = energy; ld.size = size
    lo = bpy.data.objects.new("k", ld); sc.collection.objects.link(lo); lo.location = ctr + Vector(pos); look_at(lo, ctr)
yaws = {"front": 0, "three": 35, "side": 90, "l45": 0, "wide": 0, "mouth": 0, "eye": 0}
if ortho:
    cam.data.type = "ORTHO"; cam.data.ortho_scale = 0.5
    sc.render.resolution_x, sc.render.resolution_y = 800, 1000
for vn in views:
    for o in list(bpy.data.objects):
        if o.type == "LIGHT": bpy.data.objects.remove(o)
    ya = math.radians(yaws[vn]); dist = 2.2 if vn == 'wide' else 1.15
    ctr.z = {'wide': 1.42, 'mouth': 1.498, 'eye': 1.572}.get(vn, 1.56)
    dist = {'mouth': 0.5, 'eye': 0.5}.get(vn, dist)
    cam.location = ctr + Vector((math.sin(ya) * dist, -math.cos(ya) * dist, 0)); look_at(cam, ctr)
    right = Vector((math.cos(ya), math.sin(ya), 0)); fwd = Vector((math.sin(ya), -math.cos(ya), 0))
    if vn == "l45":
        # key light 45 degrees from the side (viewer's right), slightly above, plus a very faint fill
        lp = fwd * 0.6 + right * 0.6 + Vector((0, 0, 0.35)); light(tuple(lp), 11, 0.5)
        light(tuple(fwd * 0.9 + right * -1.0), 0.6, 1.0)
    else:
        lp = fwd * 0.9 + right * -0.9 + Vector((0, 0, 0.7)); light(tuple(lp), 38, 0.9)
        light(tuple(fwd * 0.9 + right * 1.0 + Vector((0, 0, 0.1))), 4, 1.0)
    sc.render.filepath = f"{prefix}_{vn}.png"
    bpy.ops.render.render(write_still=True)
