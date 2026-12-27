"""Step 2: build the full old-man character in Blender (headless) and export glTF.

Usage: blender-python build_character.py -- <head_base.npz> <out dir> [--subdiv N]
Creates: Head (subdivided, all expression units as shape keys), Eye_L/Eye_R (own eyeballs, origin at eye centre),
Teeth_Upper/Teeth_Lower/Gums/Tongue/MouthInterior (own geometry). Everything is written by this script, no external model.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
import bpy  # noqa: E402
import bmesh  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import blender_common as bc  # noqa: E402
import hair as hair_mod  # noqa: E402

M2B = lambda p: np.array([p[0], -p[2], p[1]])  # MakeHuman/glTF space -> Blender space (Z up)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def sculpt_offsets(co_b, polys):
    """Large-scale bone and ear structure the MakeHuman base mesh lacks (the clay render of the plain base looks like an egg):
    a flatter skull, brow ridge, temporal hollows, cheek bones with hollow cheeks below them, jaw angle and jowls, chin, and an
    ear with rim, groove, antihelix, concha and tragus. Smooth Gaussian fields in head space, a little different left and right,
    added to the basis and to every shape key alike. Returns offsets in Blender space (metres)."""
    p = np.stack([co_b[:, 0], co_b[:, 2], -co_b[:, 1]], 1)  # glTF space: x lateral, y up, z forward
    # vertex normals (glTF space)
    nrm = np.zeros_like(p)
    for pv in polys:
        if len(pv) >= 3:
            a_, b_, c_ = p[pv[0]], p[pv[1]], p[pv[2]]
            fn = np.cross(b_ - a_, c_ - a_)
            for i in pv:
                nrm[i] += fn
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-12)
    x, y, z = p[:, 0], p[:, 1], p[:, 2]
    sgn = np.where(x >= 0, 1.0, -1.0)
    ax = np.abs(x)
    side = np.where(x >= 0, 1.0, 0.0)  # right (+x) and left differ a little: an invented face is never symmetric
    def g(c, sg):
        return np.exp(-0.5 * (((ax - c[0]) / sg[0]) ** 2 + ((y - c[1]) / sg[1]) ** 2 + ((z - c[2]) / sg[2]) ** 2))
    head = smoothstep(0.64, 0.68, y) * smoothstep(0.30, 0.22, ax * 0 + np.abs(x) * 2)  # restrict to head, not shoulders
    off = np.zeros_like(p)
    # flatter, narrower skull above the brow
    k = 0.05 * smoothstep(0.80, 0.88, y)
    off[:, 0] -= x * k
    off[:, 2] -= (z - 0.03) * k
    off[:, 1] -= 0.007 * smoothstep(0.85, 0.89, y)
    def bump(c, sg, amp_mm, amp_r=None, direction=None):
        amp = np.where(side > 0.5, amp_mm if amp_r is None else amp_r, amp_mm) * 0.001
        d = nrm if direction is None else np.broadcast_to(np.array(direction, float), nrm.shape).copy()
        if direction is not None:
            d[:, 0] *= sgn
        off[:] += (g(c, sg) * amp)[:, None] * d
    bump((0.072, 0.795, 0.065), (0.012, 0.025, 0.030), -5.0, -4.0)          # temporal hollow
    bump((0.0, 0.806, 0.122), (0.045, 0.007, 0.020), 3.5, direction=(0, 0, 1))   # brow ridge
    bump((0.062, 0.742, 0.085), (0.016, 0.014, 0.020), 4.5, 3.5)             # cheek bone
    bump((0.048, 0.708, 0.095), (0.020, 0.018, 0.020), -4.5, -3.5)           # hollow cheek below it
    bump((0.066, 0.672, 0.040), (0.012, 0.014, 0.030), 3.5, 2.5)             # jaw angle
    bump((0.045, 0.675, 0.095), (0.020, 0.012, 0.020), 2.5, 3.5)             # jowl
    bump((0.0, 0.655, 0.115), (0.020, 0.015, 0.020), 3.0, direction=(0, 0, 1))   # chin
    # ear: centre (0.083, 0.7675, 0.048); u forward (+z), v up
    cx, cy, cz = 0.083, 0.7675, 0.048
    u = (z - cz) / 0.026
    v = (y - cy) / 0.036
    rho = np.sqrt(u * u + v * v)
    em = smoothstep(1.35, 1.05, rho) * smoothstep(0.060, 0.070, ax) * (z < 0.085)
    ang = np.arctan2(v, u)
    helix = np.exp(-0.5 * ((rho - 0.88) / 0.09) ** 2) * (2.8 + 0.8 * np.cos(ang))
    scapha = -np.exp(-0.5 * ((rho - 0.68) / 0.07) ** 2) * 1.4
    anti = np.exp(-0.5 * ((rho - 0.50) / 0.08) ** 2) * (u < 0.35) * 2.0
    stem = np.exp(-0.5 * ((np.abs(v - 0.25) - 0.0) / 0.1) ** 2) * (u < 0.1) * (u > -0.3) * 1.5 * np.exp(-0.5 * (u / 0.4) ** 2)
    concha = -np.exp(-0.5 * (rho / 0.34) ** 2) * 4.0
    tragus = np.exp(-0.5 * (((u - 0.82) / 0.14) ** 2 + ((v + 0.02) / 0.16) ** 2)) * 3.5
    lobe = np.exp(-0.5 * (((u + 0.05) / 0.3) ** 2 + ((v + 0.95) / 0.25) ** 2)) * 1.5
    ear_mm = helix + scapha + anti + stem + concha + tragus + lobe
    off[:, 0] += sgn * em * ear_mm * 0.001
    # the back of the ear stands off the skull a few millimetres
    off[:, 0] += sgn * em * 0.0065 * smoothstep(0.45, 1.0, -u) * smoothstep(1.3, 0.2, rho)
    off *= head[:, None]
    return np.stack([off[:, 0], -off[:, 2], off[:, 1]], 1)  # back to Blender space


def subdivided_head(ob, levels):
    """Applies Catmull-Clark to the basis and to every shape key (the operator is linear, so we evaluate each shape
    on a copy) and returns a new object with real shape keys on the subdivided mesh."""
    deps = bpy.context.evaluated_depsgraph_get()
    names = [k.name for k in ob.data.shape_keys.key_blocks]

    def eval_with(coords):
        me = bpy.data.meshes.new("tmp")
        src = ob.data
        me.from_pydata([tuple(c) for c in coords], [], [tuple(p.vertices) for p in src.polygons])
        me.update()
        uvl = me.uv_layers.new(name="UVMap")
        uvl.data.foreach_set("uv", np.array([l.uv for l in src.uv_layers[0].data]).flatten())
        t = bpy.data.objects.new("tmp", me)
        bpy.context.scene.collection.objects.link(t)
        m = t.modifiers.new("s", "SUBSURF")
        m.levels = levels
        m.render_levels = levels
        m.uv_smooth = "PRESERVE_BOUNDARIES"
        m.boundary_smooth = "PRESERVE_CORNERS"
        deps.update()
        ev = t.evaluated_get(deps)
        tm = ev.to_mesh()
        co = np.array([v.co[:] for v in tm.vertices])
        polys = [tuple(p.vertices) for p in tm.polygons]
        uv = np.array([l.uv for l in tm.uv_layers[0].data])
        ev.to_mesh_clear()
        bpy.data.objects.remove(t)
        bpy.data.meshes.remove(me)
        return co, polys, uv

    basis_co = np.array([v.co[:] for v in ob.data.vertices])
    co0, polys, uv = eval_with(basis_co)
    sculpt = sculpt_offsets(co0, polys)
    co0 = co0 + sculpt
    me = bpy.data.meshes.new("HeadMesh")
    me.from_pydata(co0.tolist(), [], polys)
    me.update()
    uvl = me.uv_layers.new(name="UVMap")
    uvl.data.foreach_set("uv", uv.flatten())
    uvl2 = me.uv_layers.new(name="UV2")  # copy for the tiled pore detail layer (StandardMaterial3D detail uses UV2)
    uvl2.data.foreach_set("uv", uv.flatten())
    for p in me.polygons:
        p.use_smooth = True
    head = bpy.data.objects.new("Head", me)
    bpy.context.scene.collection.objects.link(head)
    head.shape_key_add(name="Basis")
    for nm in names[1:]:
        sk_co = np.array([v.co[:] for v in ob.data.shape_keys.key_blocks[nm].data])
        c, _, _ = eval_with(sk_co)
        c = c + sculpt
        k = head.shape_key_add(name=nm)
        k.data.foreach_set("co", c.flatten())
        k.value = 0.0
    return head


def make_eye(name, center_b, radius=0.0121, cornea_bulge=0.0024, cornea_half_angle=30.0, seg=64, rings=40):
    """Eyeball with a cornea dome. Local +Y_blender is... the eye looks to Blender -Y (MakeHuman +Z).
    UV: planar from the front, centre (0.5, 0.5), eye diameter = 1.0 in UV (EyeMaterial iris_center/iris_radius)."""
    bm = bmesh.new()
    verts = []
    for i in range(rings + 1):
        th = math.pi * i / rings  # angle from the front axis
        for j in range(seg):
            ph = 2 * math.pi * j / seg
            r = radius + cornea_bulge * (1 - smoothstep(0.0, math.radians(cornea_half_angle), np.array(th))) ** 1.0
            x, z = math.sin(th) * math.cos(ph) * r, math.sin(th) * math.sin(ph) * r
            y = -math.cos(th) * r  # front is -Y
            verts.append(bm.verts.new((x, y, z)))
    for i in range(rings):
        for j in range(seg):
            a, b = verts[i * seg + j], verts[i * seg + (j + 1) % seg]
            c, d = verts[(i + 1) * seg + (j + 1) % seg], verts[(i + 1) * seg + j]
            if i == 0:
                bm.faces.new((a, c, d))
            elif i == rings - 1:
                bm.faces.new((a, b, d))
            else:
                bm.faces.new((a, b, c, d))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    uvl = bm.loops.layers.uv.new("UVMap")
    for f in bm.faces:
        for l in f.loops:
            p = l.vert.co
            # planar from the front; the back hemisphere is mirrored onto the same disc (never seen)
            l[uvl].uv = (0.5 + p.x / (2 * (radius + cornea_bulge)), 0.5 + p.z / (2 * (radius + cornea_bulge)))
    for f in bm.faces:
        f.smooth = True
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    ob.location = center_b
    bpy.context.scene.collection.objects.link(ob)
    return ob


def rounded_box(name, size, bevel=0.0007, subdiv=2):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=size, verts=bm.verts)
    bmesh.ops.bevel(bm, geom=list(bm.verts) + list(bm.edges), offset=bevel, segments=2, affect="EDGES")
    bmesh.ops.subdivide_edges(bm, edges=bm.edges, cuts=subdiv, use_grid_fill=True)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    return me


def build_teeth(joint, rng, upper, scale_w):
    """Dental arch from 12 teeth along an ellipse. joint: Blender-space centre of the helper row, scale_w: arch width."""
    cx, cy, cz = joint
    half_w = scale_w / 2
    depth = 0.030
    # (width, height, thickness) in metres, from front to back: central, lateral, canine, 2 premolars, 1 molar
    shape = [(0.0085, 0.0105, 0.0070), (0.0067, 0.0090, 0.0065), (0.0075, 0.0100, 0.0075),
             (0.0068, 0.0082, 0.0085), (0.0066, 0.0080, 0.0088), (0.0102, 0.0075, 0.0100)]
    if not upper:
        shape = [(0.0058, 0.0088, 0.0060), (0.0062, 0.0092, 0.0062), (0.0068, 0.0102, 0.0072),
                 (0.0068, 0.0082, 0.0085), (0.0070, 0.0080, 0.0088), (0.0105, 0.0075, 0.0100)]
    objs = []
    # arc length positions
    s = 0.0
    spans = []
    for side in (1, -1):
        s = 0.0045 if side == 1 else -0.0045
        for t_i, (w, h, th) in enumerate(shape):
            s_c = s + side * w / 2
            s = s + side * w
            spans.append((s_c, w, h, th, t_i, side))
    for s_c, w, h, th, ti, side in spans:
        # ellipse x = a sin(a), y(forward) = b cos(a), arc length approx; solve angle by ratio
        a_x, b_y = half_w, depth
        ang = s_c / ((a_x + b_y) * 0.5)
        x = a_x * math.sin(ang)
        y = -(b_y * math.cos(ang))  # towards the front = -Y in Blender
        tang = math.atan2(b_y * math.sin(ang), a_x * math.cos(ang))
        me = rounded_box("tooth", (w * rng.uniform(0.93, 1.05), th, h * rng.uniform(0.92, 1.06)), 0.0008)
        ob = bpy.data.objects.new("tooth", me)
        ob.location = (cx + x, cy + y + depth * 0.5, cz)
        ob.rotation_euler = (math.radians(rng.uniform(-3, 3)), math.radians(rng.uniform(-3, 3)),
                             tang + math.radians(rng.uniform(-4, 4)))
        bpy.context.scene.collection.objects.link(ob)
        objs.append(ob)
    return objs


def join(objs, name):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.join()
    res = bpy.context.view_layer.objects.active
    res.name = name
    res.data.name = name
    return res


def uv_ellipsoid(name, center, radii, seg=32, rings=20):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=seg, v_segments=rings, radius=1.0)
    bmesh.ops.scale(bm, vec=radii, verts=bm.verts)
    bmesh.ops.translate(bm, vec=center, verts=bm.verts)
    for f in bm.faces:
        f.smooth = True
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def main():
    argv = sys.argv[sys.argv.index("--") + 1:]
    npz, out = argv[0], argv[1]
    levels = int(argv[argv.index("--subdiv") + 1]) if "--subdiv" in argv else 2
    os.makedirs(out, exist_ok=True)
    bc.reset()
    rng = np.random.default_rng(7)
    ob0, d = bc.head_mesh_from_npz(npz)
    ob0.name = "src"
    head = subdivided_head(ob0, levels)
    bpy.data.objects.remove(ob0)
    head.name = "Head"
    jp = dict(zip([str(n) for n in d["joint_names"]], d["joint_pos"]))
    # Eyes. MakeHuman eye sockets are made for a 30 mm helper eye: use a slightly large eye and a slight lid-gap
    el = make_eye("Eye_L", Vector(M2B(jp["joint-l-eye"])) + Vector((0, 0, -0.0013)))
    er = make_eye("Eye_R", Vector(M2B(jp["joint-r-eye"])) + Vector((0, 0, -0.0013)))
    # Teeth, gums, tongue, mouth interior
    up = jp["helper-upper-teeth"]
    lo = jp["helper-lower-teeth"]
    tu = build_teeth(M2B(up) + np.array([0, 0.0, 0.004]), rng, True, 0.050)
    tl = build_teeth(M2B(lo) + np.array([0, 0.0, 0.004]), rng, False, 0.046)
    teeth_u = join(tu, "Teeth_Upper")
    teeth_l = join(tl, "Teeth_Lower")
    tongue_c = M2B(jp["helper-tongue"])
    tongue = uv_ellipsoid("Tongue", tongue_c + np.array([0, 0.0, 0.002]), (0.024, 0.036, 0.011))
    cavity = uv_ellipsoid("MouthInterior", M2B(jp["helper-tongue"]) + np.array([0, 0.012, 0.012]), (0.032, 0.038, 0.034))
    # Hair ribbons (computed on the neutral subdivided head in glTF space)
    co_b = np.array([v.co[:] for v in head.data.vertices])
    gco_h = np.stack([co_b[:, 0], co_b[:, 2], -co_b[:, 1]], 1)
    tr = np.array([tuple(p.vertices[:3]) for p in head.data.polygons])
    tr = np.concatenate([tr, np.array([(p.vertices[0], p.vertices[2], p.vertices[3]) for p in head.data.polygons])])
    lashes = {k: d[k] for k in ("l_eyelashes_1", "l_eyelashes_2", "r_eyelashes_1", "r_eyelashes_2")}
    hair_objs = []
    for nm, (hv, hf, huv, hcol) in hair_mod.build_all(gco_h, tr, jp, lashes).items():
        bv = np.stack([hv[:, 0], -hv[:, 2], hv[:, 1]], 1)
        me = bpy.data.meshes.new(nm)
        me.from_pydata(bv.tolist(), [], hf.tolist())
        me.update()
        uvl = me.uv_layers.new(name="UVMap")
        loop_uv = huv[np.array([l.vertex_index for l in me.loops])]
        uvl.data.foreach_set("uv", loop_uv.flatten())
        me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))  # shared vertices: 3x smaller glTF
        ca = me.color_attributes.new(name="Col", type="BYTE_COLOR", domain="POINT")
        ca.data.foreach_set("color", np.concatenate([hcol, np.ones((len(hcol), 1))], 1).flatten().tolist())
        ob = bpy.data.objects.new(nm, me)
        bpy.context.scene.collection.objects.link(ob)
        hair_objs.append(ob)
    # Shirt: the lower neck/shoulder part of the head mesh pushed outwards, open at the front (V), given thickness.
    gv = gco_h
    poly_v = [list(p.vertices) for p in head.data.polygons]
    keep = [pv for pv in poly_v if gv[pv, 1].max() < 0.660]
    cen = [gv[pv].mean(0) for pv in keep]
    zc = float(gv[gv[:, 1] < gv[:, 1].min() + 0.003, 2].mean())
    keep = [pv for pv, c in zip(keep, cen) if not (c[2] > zc + 0.01 and abs(c[0]) < 0.012 + 0.9 * max(c[1] - 0.628, 0.0))]
    used = sorted({i for pv in keep for i in pv})
    remap = {o: n_ for n_, o in enumerate(used)}
    vn_b = np.array([v.normal[:] for v in head.data.vertices])
    # folds: low-frequency radial creases that grow towards the shoulders, plus a collar that stands off the neck
    g_ = gv[used]
    ang_ = np.arctan2(g_[:, 0], g_[:, 2] - zc)
    below = np.clip((0.655 - g_[:, 1]) / 0.04, 0, 1)
    fold = np.sin(ang_ * 9 + 3.0 * np.sin(ang_ * 3 + g_[:, 1] * 40)) * 0.0045 * below + np.sin(g_[:, 1] * 160 + ang_ * 4) * 0.0016 * below
    stand = 0.011 * np.clip((g_[:, 1] - 0.628) / 0.03, 0, 1) ** 1.5
    sh_v = co_b[used] + vn_b[used] * (0.0045 + stand + fold)[:, None]
    me = bpy.data.meshes.new("Shirt")
    me.from_pydata(sh_v.tolist(), [], [[remap[i] for i in pv] for pv in keep])
    me.update()
    for p_ in me.polygons:
        p_.use_smooth = True
    shirt = bpy.data.objects.new("Shirt", me)
    bpy.context.scene.collection.objects.link(shirt)
    md = shirt.modifiers.new("solid", "SOLIDIFY"); md.thickness = 0.0055; md.offset = 1.0
    dg = bpy.context.evaluated_depsgraph_get()
    me2 = bpy.data.meshes.new_from_object(shirt.evaluated_get(dg))
    shirt.modifiers.clear(); shirt.data = me2
    hair_objs.append(shirt)
    rim_parts = {**hair_mod.tear_lines(jp, lashes), **hair_mod.tear_lines(jp, lashes, radius=0.00062, seg=8, prefix="LidRim", back=0.00032, gaps=False)}
    for nm, (tv, tf) in rim_parts.items():
        bv = np.stack([tv[:, 0], -tv[:, 2], tv[:, 1]], 1)
        me = bpy.data.meshes.new(nm)
        me.from_pydata(bv.tolist(), [], tf.tolist())
        me.update()
        for p_ in me.polygons:
            p_.use_smooth = True
        ob = bpy.data.objects.new(nm, me)
        bpy.context.scene.collection.objects.link(ob)
        hair_objs.append(ob)
    for nm, c_ in hair_mod.caruncles(jp, lashes).items():
        ob = uv_ellipsoid(nm, M2B(c_), (0.0013, 0.0017, 0.0010))
        for p_ in ob.data.polygons:
            p_.use_smooth = True
    for o in (head, el, er, teeth_u, teeth_l, tongue, cavity):
        o.select_set(False)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out, "oldman_geometry.blend"))
    # Dump the subdivided neutral head in glTF space (x, y_up, z_forward) for the texture generator.
    co = np.array([v.co[:] for v in head.data.vertices])
    gco = np.stack([co[:, 0], co[:, 2], -co[:, 1]], 1)
    tris, tuv, tri_base = [], [], []
    per = 4 ** levels
    uvd = head.data.uv_layers[0].data
    for p in head.data.polygons:
        vs, ls = list(p.vertices), list(p.loop_indices)
        base_id = p.index // per
        for k in range(1, len(vs) - 1):
            tri_base.append(base_id)
            tris.append((vs[0], vs[k], vs[k + 1]))
            tuv.append([uvd[ls[0]].uv[:], uvd[ls[k]].uv[:], uvd[ls[k + 1]].uv[:]])
    np.savez_compressed(os.path.join(out, "head_subdiv.npz"), verts=gco, tris=np.array(tris), tri_uv=np.array(tuv), tri_base=np.array(tri_base), quad_orig=d["quad_orig"],
                        joint_names=d["joint_names"], joint_pos=d["joint_pos"])
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.gltf(filepath=os.path.join(out, "old_man_still.glb"), export_format="GLB", use_selection=True,
                              export_apply=False, export_morph=False, export_tangents=True,
                              export_materials="NONE", export_yup=True, export_image_format="NONE",
                              export_cameras=False, export_vertex_color="ACTIVE", export_lights=False, export_extras=True)
    bpy.ops.export_scene.gltf(filepath=os.path.join(out, "old_man.glb"), export_format="GLB", use_selection=True,
                              export_apply=False, export_morph=True, export_morph_normal=True, export_tangents=True,
                              export_materials="NONE", export_yup=True, export_image_format="NONE",
                              export_cameras=False, export_vertex_color="ACTIVE", export_lights=False, export_extras=True)
    print("OBJECTS", [o.name for o in bpy.data.objects])
    print("HEAD verts", len(head.data.vertices), "shapes", len(head.data.shape_keys.key_blocks))


if __name__ == "__main__":
    main()
