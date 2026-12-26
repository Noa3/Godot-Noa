"""Hair as thin ribbons (cards without texture): eyebrows, eyelashes, a sparse white fringe at the sides and back.
All numbers are hand-set for an old man. Positions come from the head mesh (glTF space: x lateral, y up, z forward)."""
import numpy as np
from scipy.spatial import cKDTree


def vertex_normals(v, t):
    fn = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
    vn = np.zeros_like(v)
    for i in range(3):
        np.add.at(vn, t[:, i], fn)
    return vn / (np.linalg.norm(vn, axis=1, keepdims=True) + 1e-12)


def unit(a):
    return a / (np.linalg.norm(a, axis=-1, keepdims=True) + 1e-12)


def make_strand(root, n, d0, length, pts=6, gravity=0.0, curl=0.0, rng=None, lift=0.35):
    """Polyline from `root`. d0: wanted growth direction (will be tilted off the skin by `lift`)."""
    d = unit(d0 - n * np.dot(d0, n))
    d = unit(d * (1 - lift) + n * lift)
    p = [root + n * 0.0002]
    step = length / (pts - 1)
    up = np.array([0, -1.0, 0])
    rnd = rng.standard_normal(3) * curl if rng is not None else 0
    for i in range(pts - 1):
        d = unit(d + up * gravity * (i + 1) / pts + rnd * 0.15)
        p.append(p[-1] + d * step)
    return np.array(p)


def ribbons(strands, width, rng, tip=0.25, refs=None):
    """strands: list of (k,3) arrays. Returns verts, faces, uvs (u constant per strand for the colour lookup)."""
    V, F, UV = [], [], []
    for si, s in enumerate(strands):
        k = len(s)
        t = unit(np.gradient(s, axis=0))
        ref = refs[si] if refs is not None else np.array([0, 0, 1.0])
        w = unit(np.cross(t, ref))
        wid = width * np.linspace(1, tip, k)[:, None] * (0.8 + 0.4 * rng.random())
        base = len(V)
        for i in range(k):
            V.append(s[i] - w[i] * wid[i] / 2)
            V.append(s[i] + w[i] * wid[i] / 2)
        u = rng.random()
        for i in range(k):
            vv = i / (k - 1)
            UV.append((u, vv))
            UV.append((u, vv))
        for i in range(k - 1):
            a = base + 2 * i
            F.append((a, a + 1, a + 3))
            F.append((a, a + 3, a + 2))
    return np.array(V), np.array(F), np.array(UV)


def build_all(head_v, head_t, joints, lashes, seed=5):
    """Returns dict name -> (verts, faces, uv) in glTF space."""
    rng = np.random.default_rng(seed)
    vn = vertex_normals(head_v, head_t)
    tree = cKDTree(head_v)
    eL, eR = np.array(joints["joint-l-eye"]), np.array(joints["joint-r-eye"])
    ey, ez = (eL[1] + eR[1]) / 2, (eL[2] + eR[2]) / 2
    out = {}

    def surf(p_xyz, zguess):
        """Nearest head surface point to a wanted (x, y) with the surface z close to zguess."""
        q = np.array([p_xyz[0], p_xyz[1], zguess])
        _, i = tree.query(q)
        return head_v[i], vn[i]

    # ---- eyebrows: thick, long, grey, a few stray hairs
    strands, refs = [], []
    for s in (1, -1):
        for _ in range(430):
            u = rng.random() ** 0.85
            cx = s * (0.0105 + 0.045 * u)
            cy = ey + 0.0185 + 0.0105 * np.sin(np.pi * min(u * 0.92, 1)) - 0.010 * u * u
            th = 0.0085 * (1 - 0.55 * u) + 0.002
            off = (rng.random() - 0.5) * 2 * th
            # find surface: z guess from eyeball front plus brow ridge
            r_, n_ = surf((cx, cy + off), ez + 0.03)
            ang = np.radians(78 - 105 * u + rng.normal(0, 9))
            d0 = np.array([s * np.cos(ang), np.sin(ang), 0.0])
            ln = rng.uniform(0.007, 0.014) * (1.6 if rng.random() < 0.06 else 1.0)
            strands.append(make_strand(r_, n_, d0, ln, 5, gravity=0.12, curl=0.3, rng=rng, lift=0.45))
            refs.append(n_)
    out["Brows"] = ribbons(strands, 0.00021, rng, 0.25, refs)

    # ---- eyelashes from the lash helper rows of the base mesh (CC0 data used only as positions)
    strands, refs = [], []
    for side, e, k1, k2 in ((1, eL, "l_eyelashes_1", "l_eyelashes_2"), (-1, eR, "r_eyelashes_1", "r_eyelashes_2")):
        for key, count, length, up in ((k2, 26, 0.0085, True), (k1, 15, 0.0040, False)):
            H = lashes[key]
            dist = np.linalg.norm(H - e, axis=1)
            roots = H[dist < np.percentile(dist, 55)]
            roots = roots[np.argsort(roots[:, 0])]
            for _ in range(count):
                t = rng.random()
                pidx = t * (len(roots) - 1)
                i0 = int(pidx)
                r_ = roots[i0] * (1 - (pidx - i0)) + roots[min(i0 + 1, len(roots) - 1)] * (pidx - i0)
                outward = unit(r_ - e)
                d0 = outward * (1.0 if up else 0.7) + np.array([0, 0.9 if up else -0.7, 0.0]) + np.array([0, 0, 0.5])
                d0[0] *= 0.6
                n_ = unit(np.array([0, 0.3 if up else -0.3, 1.0]))
                strands.append(make_strand(r_, n_, unit(d0), length * rng.uniform(0.7, 1.2), 5, gravity=-0.35 if up else 0.1,
                                           curl=0.15, rng=rng, lift=0.0))
                refs.append(np.array([side * 1.0, 0, 0]))
    out["Lashes"] = ribbons(strands, 0.00022, rng, 0.2, refs)

    # ---- sparse white fringe: sides and back below the bald crown, not on the ears
    cand = np.nonzero((head_v[:, 1] < ey + 0.092) & (head_v[:, 1] > ey - 0.075) &
                      ((head_v[:, 2] < ez - 0.045) | (np.abs(head_v[:, 0]) > 0.072)) &
                      (head_v[:, 2] < ez + 0.0))[0]
    ear = (np.abs(head_v[cand, 0]) > 0.062) & (np.hypot(head_v[cand, 2] - (ez - 0.075), head_v[cand, 1] - (ey - 0.017)) < 0.046)
    cand = cand[~ear]
    # temple edge: thin out towards the front
    keep = rng.random(len(cand)) < np.clip((ez - 0.0 - head_v[cand, 2]) / 0.06 + 0.35, 0.1, 1.0)
    cand = cand[keep]
    # about 4500 strands
    pick = rng.choice(cand, size=min(5200, len(cand)), replace=False)
    strands, refs = [], []
    for i in pick:
        r_, n_ = head_v[i], vn[i]
        ln = rng.uniform(0.010, 0.026) * (1.6 if rng.random() < 0.08 else 1.0)
        side_flow = np.array([np.sign(r_[0]) * 0.2, -1.0, -0.25 * (r_[2] > ez - 0.0)])
        strands.append(make_strand(r_, n_, unit(side_flow), ln, 6, gravity=0.35, curl=0.6, rng=rng, lift=0.5))
        refs.append(n_)
    out["HairFringe"] = ribbons(strands, 0.00013, rng, 0.15, refs)
    return out


def tear_lines(joints, lashes, radius=0.00038, seg=6):
    """Thin tubes along the lid margins (upper row inner->outer, lower row outer->inner): the wet rim / tear meniscus.
    Positions come from the lash helper rows of the base mesh. Returns dict name -> (verts, faces)."""
    out = {}
    for side, e, k1, k2, nm in ((1, np.array(joints["joint-l-eye"]), "l_eyelashes_1", "l_eyelashes_2", "TearLine_L"),
                                (-1, np.array(joints["joint-r-eye"]), "r_eyelashes_1", "r_eyelashes_2", "TearLine_R")):
        def margin(H):
            d = np.linalg.norm(H - e, axis=1)
            r = H[d < np.percentile(d, 50)]
            r = r[np.argsort(r[:, 0])]
            # smooth the polyline a little
            if len(r) > 5:
                k = np.ones(3) / 3
                for c in range(3):
                    r[1:-1, c] = np.convolve(r[:, c], k, mode="same")[1:-1]
            return r
        up = margin(lashes[k2])
        lo = margin(lashes[k1])[::-1]
        loop = np.concatenate([up, lo])
        V, F = [], []
        n_pts = len(loop)
        t = unit(np.gradient(loop, axis=0))
        for i in range(n_pts):
            a = unit(np.cross(t[i], np.array([0, 0, 1.0])))
            b = unit(np.cross(t[i], a))
            for j in range(seg):
                ang = 2 * np.pi * j / seg
                V.append(loop[i] + (a * np.cos(ang) + b * np.sin(ang)) * radius)
        for i in range(n_pts - 1):
            for j in range(seg):
                a0, a1 = i * seg + j, i * seg + (j + 1) % seg
                F.append((a0, a1, a1 + seg))
                F.append((a0, a1 + seg, a0 + seg))
        out[nm] = (np.array(V), np.array(F))
    return out
