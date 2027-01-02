# Makes the files of tests/hair_groom/data with Blender (pip install bpy numpy). Not needed to run the test, which only reads the files.
#   python make_test_data.py <output folder>
# Two grooms of 60 strands with 8 points each on a made-up sphere "head": one at the origin, one under a moved, rotated and scaled parent.
# Every file is written as Alembic and as USD text, and the world positions Blender computes are written to expected.json
# in the engine's frame (y up: x, z, -y), so the test can check both readers against what Blender itself says.
import json
import math
import os
import random
import sys

import bpy

out = sys.argv[-1]
os.makedirs(out, exist_ok=True)
random.seed(3)
expected = {}


def make_groom(name, parent=None):
    hair = bpy.data.hair_curves.new(name)
    obj = bpy.data.objects.new(name, hair)
    bpy.context.collection.objects.link(obj)
    n, pts = 60, 8
    hair.add_curves([pts] * n)
    pos = []
    for i in range(n):
        th = random.uniform(0, 2 * math.pi)
        ph = random.uniform(0.1, 1.2)
        d = (math.sin(ph) * math.cos(th), math.sin(ph) * math.sin(th), math.cos(ph))
        for k in range(pts):
            r = 0.1 + 0.02 * k
            pos.append((d[0] * r, d[1] * r, d[2] * r - 0.004 * k * k))
    hair.points.foreach_set("position", [c for p in pos for c in p])
    if parent:
        obj.parent = parent
    return obj


def world_points(obj):
    bpy.context.view_layer.update()
    m = obj.matrix_world
    pts = [m @ p.position for p in obj.data.points]
    return [[p.x, p.z, -p.y] for p in pts]


def export(stem):
    bpy.ops.wm.usd_export(filepath=os.path.join(out, stem + ".usda"), export_hair=True, export_materials=False)
    bpy.ops.wm.alembic_export(filepath=os.path.join(out, stem + ".abc"), export_hair=True, export_particles=True)


bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.mesh.primitive_uv_sphere_add(segments=24, ring_count=12, radius=0.1)
bpy.context.object.name = "Head"
plain = make_groom("Hair")
expected["hair"] = world_points(plain)
export("hair")

bpy.ops.wm.read_factory_settings(use_empty=True)
random.seed(3)
parent = bpy.data.objects.new("Rig", None)
bpy.context.collection.objects.link(parent)
parent.location = (0.2, 0.1, -0.3)
parent.rotation_euler = (0.3, 0.5, 0.7)
parent.scale = (1.5, 1.5, 1.5)
moved = make_groom("Hair", parent)
expected["hair_xform"] = world_points(moved)
export("hair_xform")

with open(os.path.join(out, "expected.json"), "w") as f:
    json.dump(expected, f)
print("done")
