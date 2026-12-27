"""Neutral clay renders: mid-grey material, one soft side light, no hair. Usage: python clay_rig.py -- <blend> <object name> <out prefix> <cx> <cy> <cz> [--eyes name1,name2] [--front -y]"""
import bpy, sys, math
import numpy as np
from mathutils import Vector
a = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.open_mainfile(filepath=a[0])
name, prefix = a[1], a[2]
ctr = Vector((float(a[3]), float(a[4]), float(a[5])))
keep = {name} | set(x for x in (a[a.index("--eyes") + 1].split(",") if "--eyes" in a else []) if x)
for o in bpy.data.objects:
    if o.name not in keep:
        o.hide_render = True; o.hide_viewport = True
def clay(rgb, rough=0.65):
    m = bpy.data.materials.new("clay"); m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]; b.inputs["Base Color"].default_value = (*rgb, 1); b.inputs["Roughness"].default_value = rough
    return m
for o in bpy.data.objects:
    if o.name in keep and o.type == "MESH":
        o.data.materials.clear(); o.data.materials.append(clay((0.42, 0.42, 0.42) if o.name == name else (0.55, 0.55, 0.55)))
        for m in o.modifiers:
            if m.type == "MULTIRES":
                m.levels = m.total_levels; m.render_levels = m.total_levels
sc = bpy.context.scene
sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.samples = 48; sc.cycles.use_denoising = True
sc.view_settings.view_transform = "Standard"
sc.render.resolution_x, sc.render.resolution_y = 640, 800
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (0.05, 0.05, 0.055, 1); w.node_tree.nodes["Background"].inputs[1].default_value = 1.0
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam); sc.camera = cam
cam.data.lens = 85
def look_at(obj, target):
    d = target - obj.location
    obj.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
def light(pos, energy, size):
    ld = bpy.data.lights.new("k", "AREA"); ld.energy = energy; ld.size = size
    lo = bpy.data.objects.new("k", ld); sc.collection.objects.link(lo); lo.location = ctr + Vector(pos); look_at(lo, ctr)
views = {"front": 0, "three": 35, "side": 90}
for vn, yaw in views.items():
    for o in list(bpy.data.objects):
        if o.type == "LIGHT": bpy.data.objects.remove(o)
    ya = math.radians(yaw)
    dist = 1.15
    cam.location = ctr + Vector((math.sin(ya) * dist, -math.cos(ya) * dist, 0)); look_at(cam, ctr)
    # one big soft light from the upper left of the camera, a very weak fill from the right
    kx, ky = -math.cos(ya) * 0.8 + math.sin(ya) * -0.6, -math.sin(ya) * 0.0
    ldir = Vector((-0.9, -0.8, 0.7)); rot = Vector((math.cos(ya) * ldir.x - math.sin(ya) * ldir.y * -1, 0, 0))
    # place the light relative to the camera frame
    right = Vector((math.cos(ya), math.sin(ya), 0)); fwd = Vector((math.sin(ya), -math.cos(ya), 0))
    lp = fwd * 0.9 + right * -0.9 + Vector((0, 0, 0.7))
    light(tuple(lp), 38, 0.9)
    fp = fwd * 0.9 + right * 1.0 + Vector((0, 0, 0.1))
    light(tuple(fp), 4, 1.0)
    sc.render.filepath = f"{prefix}_{vn}.png"
    bpy.ops.render.render(write_still=True)
