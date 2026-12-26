import sys, os
sys.path.insert(0, os.path.dirname(__file__))
import bpy, numpy as np
from mathutils import Vector
import blender_common as bc

out = sys.argv[sys.argv.index("--") + 1]
npz = sys.argv[sys.argv.index("--") + 2]
bc.reset()
ob, d = bc.head_mesh_from_npz(npz, with_shape_keys=False)
sub = ob.modifiers.new("sub", "SUBSURF"); sub.levels = 2; sub.render_levels = 2
mat = bpy.data.materials.new("m"); mat.use_nodes = True
b = mat.node_tree.nodes["Principled BSDF"]
b.inputs["Base Color"].default_value = (0.55, 0.33, 0.26, 1); b.inputs["Roughness"].default_value = 0.5
ob.data.materials.append(mat)
sc = bpy.context.scene
sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.samples = 24
sc.cycles.use_denoising = True
sc.render.resolution_x = 540; sc.render.resolution_y = 640
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[1].default_value = 0.6
c = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(c); sc.camera = c
c.data.lens = 85
bv = np.array([(v.co.x, v.co.y, v.co.z) for v in ob.data.vertices])
ctr = Vector((0, 0, 0.78))  # head center height ~ 0.78 m in these coordinates
ctr = Vector((0, 0, bv[:, 2].max() - 0.12))
for name, ang in (("front", 0), ("side", 90), ("three", 35)):
    import math
    a = math.radians(ang)
    c.location = ctr + Vector((math.sin(a) * 1.1, -math.cos(a) * 1.1, 0))
    bc.look_at(c, ctr)
    # light from camera side
    for l in [o for o in bpy.data.objects if o.type == "LIGHT"]: bpy.data.objects.remove(l)
    ld = bpy.data.lights.new("k", "AREA"); ld.energy = 60; ld.size = 1.0
    lo = bpy.data.objects.new("k", ld); sc.collection.objects.link(lo)
    lo.location = c.location + Vector((-0.5, 0, 0.4)); bc.look_at(lo, ctr)
    sc.render.filepath = f"{out}/form_{name}.png"
    bpy.ops.render.render(write_still=True)
