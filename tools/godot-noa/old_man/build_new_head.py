"""Step 2 for the Blender-base head: build the character (head, eyes, brows, lashes, hair, beard, lid rims) from an aged head mesh.

Usage: python build_new_head.py -- <aged head .npz (render mesh)> <aged head .npz (texture mesh, may be the same)> <out dir>
                                   [--eye-radius 0.0121] [--no-hair]

The aged mesh files hold co (n,3, Blender object space, x lateral, face towards -y, z up), q (m,4) and uv (m,4,2) per loop.
The Blender Human Base Meshes use a half-head UDIM layout that is shared (mirrored) between both halves; here it is repacked into one
square atlas (left layout, v mod 2) so that every texel belongs to one place on the face (symmetric texturing).
Everything is shifted into the frame of the old MakeHuman pipeline (eye height 0.7845, eye depth 0.123), so hair.py, texgen.py,
render_blend.py and the Godot project can be reused unchanged. Shift in Blender space: (0, +0.015, -0.7895).
"""
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
import bpy  # noqa: E402
import numpy as np
from PIL import Image  # noqa: E402
from mathutils import Vector  # noqa: E402

import build_character as bcm  # noqa: E402
import hair as hair_mod  # noqa: E402

SHIFT_B = np.array([0.0, 0.015, -0.7895])           # object space -> old-pipeline Blender space
EYE_C = np.array([0.0329, -0.1218 - 0.016 + 0.002, 1.5737])   # eye centre (|x|, y, z) in object space of the aged head (head carried 16 mm forward; eyes 2 mm back so the lids rest on the cornea)
UV_ORIGIN = (0.030, 0.050)
UV_RANGE = 1.945


def atlas_uv(uv, q, co):
    """uv (m,4,2) per loop, faces of the right half live 2 tiles up: fold them onto the left layout, then fit the used box into [0,1]^2."""
    u = uv.copy()
    fold = u[:, :, 1].mean(1) >= 2.0
    u[fold, :, 1] -= 2.0
    u[:, :, 0] = (u[:, :, 0] - UV_ORIGIN[0]) / UV_RANGE
    u[:, :, 1] = (u[:, :, 1] - UV_ORIGIN[1]) / UV_RANGE
    return u


def b2g(co_b):
    """old-pipeline Blender space -> glTF space (x, up, forward)."""
    return np.stack([co_b[:, 0], co_b[:, 2], -co_b[:, 1]], 1)


def g2b(g):
    return np.stack([g[:, 0], -g[:, 2], g[:, 1]], 1)


def build_head_obj(name, co, q, uv):
    me = bpy.data.meshes.new(name)
    nv, nf = len(co), len(q)
    me.vertices.add(nv)
    me.vertices.foreach_set("co", co.astype(np.float32).ravel())
    me.loops.add(nf * 4)
    me.loops.foreach_set("vertex_index", q.astype(np.int32).ravel())
    me.polygons.add(nf)
    me.polygons.foreach_set("loop_start", np.arange(nf, dtype=np.int32) * 4)
    me.polygons.foreach_set("loop_total", np.full(nf, 4, np.int32))
    me.polygons.foreach_set("use_smooth", np.ones(nf, bool))
    me.update(calc_edges=True)
    layer = me.uv_layers.new(name="UVMap")
    layer.data.foreach_set("uv", uv.astype(np.float32).ravel())
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def lid_rows(co_base, co_aged, q, eye_c):
    """Lid-margin points (old-pipeline glTF space) for each eye. The eye opening is a pocket, not a hole: the skin sheet around the eye lies at
    y < -0.1285 (base head, object space), the pocket wall further back. The margin is the boundary of the skin sheet inside a small ellipse
    around the eye. Selected on the unaged base (same vertex order), positions taken from the aged mesh."""
    e = np.concatenate([q[:, [0, 1]], q[:, [1, 2]], q[:, [2, 3]], q[:, [3, 0]]])
    e = np.unique(np.sort(e, 1), axis=0)
    out = {}
    skin = co_base[:, 1] < -0.1285
    for side, tag in ((1, "l"), (-1, "r")):
        ec = np.array([side * eye_c[0], -0.1218, eye_c[2]])
        reg = ((co_base[:, 0] - ec[0]) / 0.020) ** 2 + ((co_base[:, 2] - ec[2]) / 0.0105) ** 2 < 1.0
        a, b = e[:, 0], e[:, 1]
        m = np.zeros(len(co_base), bool)
        sel = skin[a] & ~skin[b] & reg[a]; m[a[sel]] = True
        sel = skin[b] & ~skin[a] & reg[b]; m[b[sel]] = True
        pts = co_aged[m] + SHIFT_B
        zc = ec[2] + SHIFT_B[2] + 0.0004
        out[tag + "_eyelashes_2"] = b2g(pts[pts[:, 2] >= zc])
        out[tag + "_eyelashes_1"] = b2g(pts[pts[:, 2] < zc])
        print("lid margin", tag, "upper", int((pts[:, 2] >= zc).sum()), "lower", int((pts[:, 2] < zc).sum()))
    return out


def main():
    argv = sys.argv[sys.argv.index("--") + 1:]
    render_npz, tex_npz, out = argv[0], argv[1], argv[2]
    eye_r = float(argv[argv.index("--eye-radius") + 1]) if "--eye-radius" in argv else 0.0121
    os.makedirs(out, exist_ok=True)
    bcm.bc.reset()
    d = np.load(render_npz)
    co_b = d["co"].astype(np.float64) + SHIFT_B
    q = d["q"]
    uv = atlas_uv(d["uv"], q, co_b)
    head = build_head_obj("Head", co_b, q, uv)
    gv = b2g(co_b)
    tr = np.concatenate([q[:, [0, 1, 2]], q[:, [0, 2, 3]]])
    eL = np.array([EYE_C[0], EYE_C[1], EYE_C[2]]) + SHIFT_B
    eR = np.array([-EYE_C[0], EYE_C[1], EYE_C[2]]) + SHIFT_B
    my_b = 1.4985 - 0.7895                              # mouth line height in the shifted frame
    jp = {"joint-l-eye": b2g(eL[None])[0], "joint-r-eye": b2g(eR[None])[0], "helper-upper-teeth": np.array([0.0, my_b + 0.0155, 0.12])}
    t3 = np.load(tex_npz)
    base = np.load(argv[argv.index("--base-crop") + 1] if "--base-crop" in argv else "/home/user/nb/base_crop.npz")
    lashes = lid_rows(base["co"].astype(np.float64), t3["co"].astype(np.float64), t3["q"], EYE_C)
    # Eyes
    el = bcm.make_eye("Eye_L", Vector(eL), radius=eye_r)
    er = bcm.make_eye("Eye_R", Vector(eR), radius=eye_r)
    hair_objs = []
    if "--no-hair" not in argv:
        for nm, (hv, hf, huv, hcol) in hair_mod.build_all(gv, tr, jp, lashes, beard_style="stubble" if "--stubble" in argv else "full", beard_density=float(argv[argv.index("--beard-density") + 1]) if "--beard-density" in argv else 1.4).items():
            bv = g2b(hv)
            me = bpy.data.meshes.new(nm)
            me.from_pydata(bv.tolist(), [], hf.tolist())
            me.update()
            uvl = me.uv_layers.new(name="UVMap")
            loop_uv = huv[np.array([l.vertex_index for l in me.loops])]
            uvl.data.foreach_set("uv", loop_uv.flatten())
            me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
            ca = me.color_attributes.new(name="Col", type="BYTE_COLOR", domain="POINT")
            alpha = np.ones((len(hcol), 1))
            if "--hair-occlusion" in argv and nm in ("Hair", "Beard", "Brows"):   # COLOR.a = strand occlusion for StrandHairMaterial (off: alpha 1)
                alpha = hair_mod.strand_occlusion(hv)[:, None]
                print("occlusion", nm, "alpha mean %.3f p5 %.3f p95 %.3f" % (alpha.mean(), np.percentile(alpha, 5), np.percentile(alpha, 95)))
            ca.data.foreach_set("color", np.concatenate([hcol, alpha], 1).flatten().tolist())
            ob = bpy.data.objects.new(nm, me)
            bpy.context.scene.collection.objects.link(ob)
            hair_objs.append(ob)
    rim_parts = {**hair_mod.tear_lines(jp, lashes), **hair_mod.lid_rims(jp, lashes)}
    for nm, (tv, tf) in rim_parts.items():
        bv = g2b(tv)
        me = bpy.data.meshes.new(nm)
        me.from_pydata(bv.tolist(), [], tf.tolist())
        me.update()
        for p_ in me.polygons:
            p_.use_smooth = True
        ob = bpy.data.objects.new(nm, me)
        bpy.context.scene.collection.objects.link(ob)
        hair_objs.append(ob)
    for nm, c_ in hair_mod.caruncles(jp, lashes).items():
        ob = bcm.uv_ellipsoid(nm, bcm.M2B(c_), (0.0017, 0.0021, 0.0013))
        for p_ in ob.data.polygons:
            p_.use_smooth = True
    # Shirt: a plain collared shirt made from the coarse body surface, pushed outwards, with a V opening at the front and a collar that stands off the neck
    tg = t_g = None
    t = np.load(tex_npz)
    sv = t["co"].astype(np.float64) + SHIFT_B
    sq = t["q"]
    gvs = b2g(sv)
    str_ = np.concatenate([sq[:, [0, 1, 2]], sq[:, [0, 2, 3]]])
    vn_s = hair_mod.vertex_normals(gvs, str_)
    neck_band = (gvs[:, 1] > 0.59) & (gvs[:, 1] < 0.61) & (np.abs(gvs[:, 0]) < 0.07)
    zc = float(gvs[neck_band, 2].mean())
    top_y = 0.608
    keep = gvs[sq][:, :, 1].max(1) < 0.640
    kq = sq[keep]
    used = np.unique(kq)
    remap = -np.ones(len(sv), int)
    remap[used] = np.arange(len(used))
    g_ = gvs[used].copy()
    ang_ = np.arctan2(g_[:, 0], g_[:, 2] - zc)
    below = np.clip((0.60 - g_[:, 1]) / 0.05, 0, 1)
    fold = np.sin(ang_ * 9 + 3.0 * np.sin(ang_ * 3 + g_[:, 1] * 40)) * 0.0025 * below + np.sin(g_[:, 1] * 150 + ang_ * 4) * 0.0008 * below
    stand = 0.0
    # smooth the push directions first (vertex normals of the 1.5 mm body mesh jitter, which would serrate the cut edge)
    import scipy.sparse as sp
    e_ = np.sort(np.concatenate([remap[kq][:, [0, 1]], remap[kq][:, [1, 2]], remap[kq][:, [2, 3]], remap[kq][:, [3, 0]]]), axis=1)
    e_ = np.unique(e_, axis=0)
    A_ = sp.coo_matrix((np.ones(len(e_) * 2), (np.concatenate([e_[:, 0], e_[:, 1]]), np.concatenate([e_[:, 1], e_[:, 0]]))), shape=(len(g_), len(g_))).tocsr()
    An_ = sp.diags(1.0 / np.maximum(np.asarray(A_.sum(1)).ravel(), 1)) @ A_
    nn_ = vn_s[used].copy()
    for _ in range(25):
        nn_ = 0.5 * nn_ + 0.5 * (An_ @ nn_)
    nn_ /= np.linalg.norm(nn_, axis=1, keepdims=True) + 1e-12
    sh_g = g_ + nn_ * (0.0050 + stand + fold)[:, None]
    # cut the shirt: flat collar top and a V opening at the front, clipped exactly through the triangles (marching triangles on a
    # piecewise-linear signed function; kept where F <= 0), so the edges are smooth instead of a saw-tooth of removed quads
    tri = np.concatenate([remap[kq][:, [0, 1, 2]], remap[kq][:, [0, 2, 3]]])
    hw = 0.042
    ap = np.array([0.0, top_y - 0.050]); cr = np.array([hw, top_y + 0.02])
    dd = cr - ap
    nrm = np.array([dd[1], -dd[0]]) / np.hypot(*dd)          # points to +x, -y (outside of the V on the right side)
    h2 = (sh_g[:, 0] - ap[0]) * nrm[0] + (sh_g[:, 1] - ap[1]) * nrm[1]
    h1 = (sh_g[:, 0] - ap[0]) * (-nrm[0]) + (sh_g[:, 1] - ap[1]) * nrm[1]
    # neckline: an ellipse around the neck in plan view (narrower at the front, where the V runs on), so the edge lies on the shoulders
    bz = np.where(sh_g[:, 2] > zc, 0.048, 0.072)
    rr = (sh_g[:, 0] / 0.066) ** 2 + ((sh_g[:, 2] - zc) / bz) ** 2
    F = np.maximum(0.04 * (1.0 - rr), np.minimum(sh_g[:, 2] - (zc + 0.004), np.minimum(-h1, -h2)))
    Ft = F[tri]
    inside = Ft <= 0
    cnt = inside.sum(1)
    nv0 = len(sh_g)
    newv = []
    edge_id = {}
    def cross(a_, b_):
        k_ = (a_, b_) if a_ < b_ else (b_, a_)
        if k_ not in edge_id:
            fa, fb = F[k_[0]], F[k_[1]]
            t_ = fa / (fa - fb)
            newv.append(sh_g[k_[0]] * (1 - t_) + sh_g[k_[1]] * t_)
            edge_id[k_] = nv0 + len(newv) - 1
        return edge_id[k_]
    faces = [tuple(x) for x in tri[cnt == 3]]
    for ti in np.nonzero((cnt == 1) | (cnt == 2))[0]:
        t3_ = tri[ti]
        ins = [bool(F[v] <= 0) for v in t3_]
        poly = []
        for i_ in range(3):
            v0, v1 = t3_[i_], t3_[(i_ + 1) % 3]
            i0, i1 = ins[i_], ins[(i_ + 1) % 3]
            if i0:
                poly.append(v0)
            if i0 != i1:
                poly.append(cross(v0, v1))
        for k_ in range(1, len(poly) - 1):
            faces.append((poly[0], poly[k_], poly[k_ + 1]))
    allv = np.concatenate([sh_g, np.array(newv).reshape(-1, 3)])
    faces = np.array(faces)
    # keep only the largest connected piece (the cut leaves small tabs at the sides of the neck)
    import scipy.sparse as sp2
    from scipy.sparse.csgraph import connected_components
    ii = np.repeat(np.arange(len(faces)), 3)
    vv = faces.reshape(-1)
    uvn_, vinv = np.unique(vv, return_inverse=True)
    inc = sp2.coo_matrix((np.ones(len(vv)), (ii, vinv)), shape=(len(faces), len(uvn_))).tocsr()
    adj = (inc @ inc.T) > 0
    ncomp, lab = connected_components(adj, directed=False)
    big = np.argmax(np.bincount(lab))
    print("shirt pieces", ncomp, "kept faces", int((lab == big).sum()), "of", len(faces))
    faces = faces[lab == big]
    uu = np.unique(faces)
    rm2 = -np.ones(len(allv), int)
    rm2[uu] = np.arange(len(uu))
    me = bpy.data.meshes.new("Shirt")
    me.from_pydata(g2b(allv[uu]).tolist(), [], rm2[faces].tolist())
    me.update()
    for p_ in me.polygons:
        p_.use_smooth = True
    # UV in metres by box projection (dominant axis of the face normal); the weave tile is 2 cm
    gu = allv[uu]
    fv = gu[rm2[faces]]
    fn_ = np.cross(fv[:, 1] - fv[:, 0], fv[:, 2] - fv[:, 0])
    ax = np.argmax(np.abs(fn_), axis=1)
    uvl = me.uv_layers.new(name="UVMap")
    luv = np.zeros((len(faces), 3, 2))
    for a_ in range(3):
        m_ = ax == a_
        cols = {0: (2, 1), 1: (0, 2), 2: (0, 1)}[a_]
        luv[m_, :, 0] = fv[m_][:, :, cols[0]]
        luv[m_, :, 1] = fv[m_][:, :, cols[1]]
    uvl.data.foreach_set("uv", luv.reshape(-1).tolist())
    shirt = bpy.data.objects.new("Shirt", me)
    bpy.context.scene.collection.objects.link(shirt)
    md = shirt.modifiers.new("solid", "SOLIDIFY"); md.thickness = 0.0045; md.offset = 1.0
    dg = bpy.context.evaluated_depsgraph_get()
    me2 = bpy.data.meshes.new_from_object(shirt.evaluated_get(dg))
    shirt.modifiers.clear(); shirt.data = me2
    print("shirt", len(me2.vertices), len(me2.polygons))
    hd = bpy.data.objects["Head"]
    if "--sweat-uv" in argv:   # non-overlapping UV2 (cylinder) + friction / rate masks for the sweat simulation; replaces the UV1 copy used by the std detail layer
        import sweat_uv
        tex_dir_ = argv[argv.index("--sweat-uv") + 1]
        uv2l, isl_ = sweat_uv.layout_uv2(co_b, q)
        u2 = hd.data.uv_layers.new(name="UV2")
        u2.data.foreach_set("uv", uv2l.astype(np.float32).ravel())
        hd.data.uv_layers.active = hd.data.uv_layers["UVMap"]
        uv1v = np.zeros((len(co_b), 2))
        uv1v[q.ravel()] = uv.reshape(-1, 2)
        ao_ = np.asarray(Image.open(os.path.join(tex_dir_, "skin_ao.png")).convert("L"), np.float32) / 255.0
        hp = []
        for ho in hair_objs:
            if ho.name in ("Hair", "Beard", "Brows"):
                vv = np.array([v.co[:] for v in ho.data.vertices])
                hp.append((vv[0::2] + vv[1::2]) * 0.5)
        info = sweat_uv.make_masks(co_b, uv2l, q.ravel(), uv1v, np.concatenate(hp), ao_, 0.7842, 0.709, out, 4096)
        print("sweat masks", info)
    if "UV2" not in hd.data.uv_layers:   # copy for the tiled pore detail layer (StandardMaterial3D detail uses UV2)
        u2 = hd.data.uv_layers.new(name="UV2")
        u2.data.foreach_set("uv", np.array([l.uv[:] for l in hd.data.uv_layers["UVMap"].data]).flatten())
        hd.data.uv_layers.active = hd.data.uv_layers["UVMap"]
    print("HEAD top (old frame, glTF y)", max(v.co.z for v in hd.data.vertices))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out, "oldman_geometry.blend"))
    if "--glb" in argv:
        bpy.ops.object.select_all(action="SELECT")
        bpy.ops.export_scene.gltf(filepath=os.path.join(out, "old_man.glb"), export_format="GLB", use_selection=True,
                                  export_apply=False, export_morph=False, export_tangents=True,
                                  export_materials="NONE", export_yup=True, export_image_format="NONE",
                                  export_cameras=False, export_vertex_color="ACTIVE", export_lights=False, export_extras=True)
    # texture-generator input: right-half faces only (x >= 0), atlas uv, glTF space
    t = np.load(tex_npz)
    tco = t["co"].astype(np.float64) + SHIFT_B
    tq, tuv = t["q"], atlas_uv(t["uv"], t["q"], tco)
    right = tco[tq].mean(1)[:, 0] > -1e-6
    tq, tuv = tq[right], tuv[right]
    tris = np.concatenate([tq[:, [0, 1, 2]], tq[:, [0, 2, 3]]])
    tri_uv = np.concatenate([tuv[:, [0, 1, 2]], tuv[:, [0, 2, 3]]])
    np.savez_compressed(os.path.join(out, "head_subdiv.npz"), verts=b2g(tco).astype(np.float32), tris=tris, tri_uv=tri_uv.astype(np.float32),
                        tri_base=np.concatenate([np.arange(len(tq))] * 2), quad_orig=np.arange(len(tq)),
                        joint_names=np.array(list(jp.keys())), joint_pos=np.array(list(jp.values())))
    np.savez_compressed(os.path.join(out, "lashes_joints.npz"), **{k: v for k, v in lashes.items()})
    print("OBJECTS", [o.name for o in bpy.data.objects])


if __name__ == "__main__":
    main()
