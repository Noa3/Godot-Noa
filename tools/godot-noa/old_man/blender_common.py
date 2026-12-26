"""Shared Blender (bpy) helpers for the old-man benchmark."""
import bpy
import numpy as np


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def head_mesh_from_npz(path, name="Head", expression_scale=1.0, with_shape_keys=True):
    d = np.load(path)
    verts, quads, uv = d["verts"], d["quads"], d["uv"]
    me = bpy.data.meshes.new(name)
    # MakeHuman is +Y up, +Z towards viewer: same as glTF; Blender is Z up, so convert (x, -z, y).
    bv = np.stack([verts[:, 0], -verts[:, 2], verts[:, 1]], 1)
    me.from_pydata(bv.tolist(), [], quads.tolist())
    me.update()
    uvl = me.uv_layers.new(name="UVMap")
    loop_uv = uv.reshape(-1, 2)
    uvl.data.foreach_set("uv", loop_uv.flatten().tolist())
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    for p in me.polygons:
        p.use_smooth = True
    if with_shape_keys:
        ob.shape_key_add(name="Basis")
        for nm, off in zip(d["unit_names"], d["unit_offsets"]):
            sk = ob.shape_key_add(name=str(nm))
            o = np.stack([off[:, 0], -off[:, 2], off[:, 1]], 1) * expression_scale
            sk.data.foreach_set("co", (bv + o).flatten().tolist())
        sk.value = 0.0
    return ob, d


def look_at(cam, target):
    from mathutils import Vector
    direction = Vector(target) - cam.location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
