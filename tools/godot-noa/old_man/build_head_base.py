"""Step 1 of the old-man benchmark: morph the CC0 MakeHuman base mesh into our invented old man,
cut out head and neck, repack the UVs for a head-only texture, store expression units as offsets.

Usage: python build_head_base.py <mpfb2 data dir> <out dir>
Writes head_base.npz (verts in meters, +Y up, +Z forward; quads; uv; expression unit offsets).
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
import face_recipe as R  # noqa: E402
import mh_data as m  # noqa: E402


def uv_islands(quads, quv):
    """Connected UV islands as an island id per quad (connected by shared uv ids)."""
    parent = {}

    def find(a):
        while parent.setdefault(a, a) != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    for f in quv:
        for i in f[1:]:
            parent[find(f[0])] = find(i)
    roots = np.array([find(f[0]) for f in quv])
    _, ids = np.unique(roots, return_inverse=True)
    return ids


def main(data_dir, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    verts, uv, quads, quv = m.load_obj(os.path.join(data_dir, "3dobjs", "base.obj"))
    groups = m.load_groups(os.path.join(data_dir, "3dobjs", "base.obj"))
    n = len(verts)
    base = verts.copy()
    for name, w in R.MACRO + R.FACE:
        verts += w * m.load_target(m.find_target(data_dir, name), n)

    for u, w in R.BAKED_UNITS:
        verts += w * m.load_target(m.find_target(data_dir, "expression/units/caucasian/" + u), n)
    # The macro targets leave a boxy 85-degree corner between the face front and the side of the head at the temples
    # (a thin specular streak in every renderer). Round it with a weighted Laplacian smoothing of that band only.
    nb = [set() for _ in range(n)]
    for qd in quads:
        for i in range(4):
            nb[qd[i]].add(qd[(i + 1) % 4]); nb[qd[i]].add(qd[(i - 1) % 4])
    sm = lambda a_, b_, x_: np.clip((x_ - a_) / (b_ - a_), 0, 1) ** 2 * (3 - 2 * np.clip((x_ - a_) / (b_ - a_), 0, 1))
    wt = sm(0.50, 0.60, np.abs(verts[:, 0])) * sm(7.40, 7.65, verts[:, 1]) * (1 - sm(8.9, 9.1, verts[:, 1])) * (verts[:, 2] > 0.3)
    for _ in range(40):
        avg = np.array([verts[list(nb[i])].mean(0) if nb[i] and wt[i] > 0 else verts[i] for i in range(n)])
        verts = verts + (avg - verts) * (0.5 * wt)[:, None]
    joints = {k: verts[sorted(groups[k])].mean(0) * 0.1 for k in
              ("joint-l-eye", "joint-r-eye", "joint-jaw", "joint-mouth", "helper-upper-teeth",
               "helper-lower-teeth", "helper-tongue")}
    lashes = {k: verts[sorted(groups[k])] * 0.1 for k in
              ("helper-l-eyelashes-1", "helper-l-eyelashes-2", "helper-r-eyelashes-1", "helper-r-eyelashes-2")}
    sel = np.all((verts[quads, 1] > 6.15) & (np.abs(verts[quads, 0]) < 1.6), axis=1)
    quads, quv = quads[sel], quv[sel]
    used = np.unique(quads)
    remap = -np.ones(n, dtype=np.int64)
    remap[used] = np.arange(len(used))
    q = remap[quads]

    # Expression units as offsets on the same vertices (decimeters -> meters later).
    units = {}
    for u in R.EXPRESSION_UNITS:
        t = m.load_target(m.find_target(data_dir, "expression/units/caucasian/" + u), n)[used]
        units[u] = t * 0.1

    # UV repack: the big island is the face/skull (rotated: chin points to +u in the source).
    isl = uv_islands(quads, quv)
    uvq = uv[quv]  # (F,4,2)
    out_uv = np.zeros_like(uvq)
    sizes = [(i, (isl == i).sum()) for i in np.unique(isl)]
    main_id = max(sizes, key=lambda s: s[1])[0]
    boxes = {}
    for i in np.unique(isl):
        p = uvq[isl == i].reshape(-1, 2)
        boxes[i] = (p.min(0), p.max(0))
    lo, hi = boxes[main_id]
    # rotate main island 90 degrees: new_u = old_v, new_v = 1 - old_u (chin down)
    mu = isl == main_id
    main = uvq[mu].copy()
    ru = main[..., 1]
    rv = -main[..., 0]
    ru0, ru1 = (lo[1], hi[1])
    rv0, rv1 = (-hi[0], -lo[0])
    # place the face island in the left part, other islands in a strip at the right
    W, H = ru1 - ru0, rv1 - rv0
    scale = min(0.655 / W, 1.0 / H) * 0.985
    out_uv[mu, :, 0] = (ru - ru0) * scale + 0.005
    out_uv[mu, :, 1] = (rv - rv0) * scale + 0.005
    out_uv[mu, :, 1] = 1.0 - out_uv[mu, :, 1]
    x0, y_cursor = 0.665, 0.995
    for i in np.unique(isl):
        if i == main_id:
            continue
        mi = isl == i
        a, b = boxes[i]
        w, h = (b - a) * scale
        print("island", i, "size", w, h)
        if y_cursor - h < 0.0 or w > 0.33:
            raise RuntimeError("island strip full")
        out_uv[mi] = (uvq[mi] - a) * scale + np.array([x0, y_cursor - h])
        y_cursor -= h + 0.01
    np.savez_compressed(
        os.path.join(out_dir, "head_base.npz"), quad_orig=np.nonzero(sel)[0], **{k.replace("helper-", "").replace("-", "_"): v for k, v in lashes.items()},
        verts=verts[used] * 0.1, quads=q, uv=out_uv, base_verts=base[used] * 0.1,
        joint_names=np.array(list(joints)), joint_pos=np.array(list(joints.values())),
        unit_names=np.array(list(units)), unit_offsets=np.array([units[k] for k in units]),
    )
    print("verts", len(used), "quads", len(q), "islands", len(np.unique(isl)), "uv scale", scale)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
