"""Contact sheet: every expression unit alone at weight 1 (Cycles, small). Usage: python unit_grid.py -- <blend> <out.png>"""
import math, os, sys
sys.path.insert(0, os.path.dirname(__file__))
import bpy, numpy as np
from mathutils import Vector
import blender_common as bc
from PIL import Image, ImageDraw
argv = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.open_mainfile(filepath=argv[0])
head = bpy.data.objects["Head"]
for o in bpy.data.objects:
    if o.type == "MESH" and o.name != "Head" and not o.name.startswith("Eye"): o.hide_render = True
m = bpy.data.materials.new("s"); m.use_nodes = True
m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.5, 0.33, 0.27, 1)
for o in bpy.data.objects:
    if o.type == "MESH":
        o.data.materials.clear(); o.data.materials.append(m)
sc = bpy.context.scene
sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.samples = 10; sc.cycles.use_denoising = False
sc.render.resolution_x, sc.render.resolution_y = 260, 300
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[1].default_value = 0.8
c = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(c); sc.camera = c; c.data.lens = 85
top = max(v.co.z for v in head.data.vertices); ctr = Vector((0, 0, top - 0.115))
c.location = ctr + Vector((0.18, -1.0, 0.0)); bc.look_at(c, ctr)
ld = bpy.data.lights.new("k", "AREA"); ld.energy = 60; ld.size = 1.0
lo = bpy.data.objects.new("k", ld); sc.collection.objects.link(lo); lo.location = c.location + Vector((-0.5, 0, 0.4)); bc.look_at(lo, ctr)
names = [k.name for k in head.data.shape_keys.key_blocks][1:]
tiles = []
for nm in names:
    for k in head.data.shape_keys.key_blocks: k.value = 0.0
    head.data.shape_keys.key_blocks[nm].value = 1.0
    sc.render.filepath = "/tmp/_u.png"; bpy.ops.render.render(write_still=True)
    im = Image.open("/tmp/_u.png").convert("RGB"); ImageDraw.Draw(im).text((4, 4), nm, fill=(255, 255, 0)); tiles.append(im)
cols = 7; rows = math.ceil(len(tiles) / cols)
sheet = Image.new("RGB", (cols * 260, rows * 300))
for i, t in enumerate(tiles): sheet.paste(t, ((i % cols) * 260, (i // cols) * 300))
sheet.save(argv[1])
