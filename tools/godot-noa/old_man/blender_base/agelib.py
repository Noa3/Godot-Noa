"""Helpers for the aged-head clay pipeline (numpy only, plus bpy for mesh building)."""
import numpy as np

def load_full():
    co = np.load('/home/user/nb/body_l3_co.npy')
    quads = np.load('/home/user/nb/body_l3_loops.npy').reshape(-1, 4)
    uv = np.load('/home/user/nb/body_l3_uv.npy').reshape(-1, 4, 2)
    return co, quads, uv

def crop(co, quads, uv, zmin):
    keep_v = co[:, 2] > zmin
    fk = keep_v[quads].all(1)
    q = quads[fk]; u = uv[fk]
    used = np.unique(q)
    remap = -np.ones(len(co), np.int64); remap[used] = np.arange(len(used))
    return co[used].copy(), remap[q].astype(np.int32), u

def normals(co, q):
    a, b, c, d = (co[q[:, i]] for i in range(4))
    fn = np.cross(c - a, d - b)
    n = np.zeros_like(co)
    for i in range(4):
        np.add.at(n, q[:, i], fn)
    l = np.linalg.norm(n, axis=1, keepdims=True); l[l == 0] = 1
    return (n / l).astype(np.float32)

def smooth_field(co, q, f, iters=10):
    """Laplacian-smooth a per-vertex field over the quad graph."""
    n = len(co)
    e = np.concatenate([q[:, [0, 1]], q[:, [1, 2]], q[:, [2, 3]], q[:, [3, 0]]])
    e = np.concatenate([e, e[:, ::-1]])
    deg = np.bincount(e[:, 0], minlength=n).astype(np.float32); deg[deg == 0] = 1
    f = f.astype(np.float32).copy()
    for _ in range(iters):
        acc = np.zeros_like(f)
        np.add.at(acc, e[:, 0], f[e[:, 1]])
        f = 0.5 * f + 0.5 * acc / (deg[:, None] if f.ndim > 1 else deg)
    return f

def build_object(bpy, name, co, q, uv=None):
    me = bpy.data.meshes.new(name)
    nv, nf = len(co), len(q)
    me.vertices.add(nv); me.vertices.foreach_set("co", co.astype(np.float32).ravel())
    me.loops.add(nf * 4); me.loops.foreach_set("vertex_index", q.astype(np.int32).ravel())
    me.polygons.add(nf)
    me.polygons.foreach_set("loop_start", np.arange(nf, dtype=np.int32) * 4)
    me.polygons.foreach_set("loop_total", np.full(nf, 4, np.int32))
    me.polygons.foreach_set("use_smooth", np.ones(nf, bool))
    me.update(calc_edges=True)
    if uv is not None:
        l = me.uv_layers.new(name="UVMap"); l.data.foreach_set("uv", uv.astype(np.float32).ravel())
    ob = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(ob)
    return ob
