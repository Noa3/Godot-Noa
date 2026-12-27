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


def push_out(strands, tree, head_v, vn, margin=0.0016):
    """Keeps hair points outside the skin: a point closer than `margin` along the normal of the nearest vertex is lifted."""
    pts = np.concatenate(strands)
    d, i = tree.query(pts)
    side = np.einsum("ij,ij->i", pts - head_v[i], vn[i])
    fix = (side < margin) & (d < 0.02)
    pts[fix] += vn[i][fix] * (margin - side[fix])[:, None]
    out, k = [], 0
    for s_ in strands:
        out.append(pts[k:k + len(s_)])
        k += len(s_)
    return out


def make_strand(root, n, d0, length, pts=6, gravity=0.0, curl=0.0, rng=None, lift=0.35):
    pts = int(np.clip(round(length * (190 if length > 0.035 else 140)) + 3, max(pts, 5), 11 if length > 0.035 else 8))  # longer strands get more segments (no visible kinks)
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
    p = np.array(p)
    for _ in range(2):  # Laplacian smoothing of the interior points removes the visible corners of long strands
        p[1:-1] = 0.25 * p[:-2] + 0.5 * p[1:-1] + 0.25 * p[2:]
    return p


def ribbons(strands, width, rng, tip=0.25, refs=None, tones=None, spread=0.2):
    """strands: list of (k,3) arrays. Returns verts, faces, uvs (u constant per strand for the colour lookup)."""
    V, F, UV, COL = [], [], [], []
    for si, s in enumerate(strands):
        k = len(s)
        t = unit(np.gradient(s, axis=0))
        ref = refs[si] if refs is not None else np.array([0, 0, 1.0])
        w = unit(np.cross(t, ref))
        wid = width * np.linspace(1, tip, k)[:, None] * (1 - spread + 2 * spread * rng.random())
        base = len(V)
        for i in range(k):
            V.append(s[i] - w[i] * wid[i] / 2)
            V.append(s[i] + w[i] * wid[i] / 2)
        u = rng.random()
        tone = tones[si] if tones is not None else (1.0, 1.0, 1.0)
        for i in range(k):
            vv = i / (k - 1)
            UV.append((u, vv))
            UV.append((u, vv))
            COL.append(tone)
            COL.append(tone)
        for i in range(k - 1):
            a = base + 2 * i
            F.append((a, a + 1, a + 3))
            F.append((a, a + 3, a + 2))
    return np.array(V), np.array(F), np.array(UV), np.array(COL)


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
        for _ in range(700):
            u = rng.random() ** 0.85
            cx = s * (0.0105 + 0.045 * u)
            cy = ey + 0.0185 + 0.0105 * np.sin(np.pi * min(u * 0.92, 1)) - 0.010 * u * u
            th = 0.0072 * (1 - 0.5 * u) + 0.0015
            off = (rng.random() - 0.5) * 2 * th
            # find surface: z guess from eyeball front plus brow ridge
            r_, n_ = surf((cx, cy + off), ez + 0.03)
            tuft = rng.random() < 0.06  # wild long old-man brow hairs, mostly in the outer half and sweeping up/out
            ang = np.radians(62 - 95 * u + rng.normal(0, 13) + (18 if tuft else 0))
            d0 = np.array([s * np.cos(ang), np.sin(ang), 0.0])
            ln = rng.uniform(0.0065, 0.0115) * (rng.uniform(1.5, 2.0) if tuft else 1.0)
            strands.append(make_strand(r_, n_, d0, ln, 6, gravity=0.05 if tuft else 0.10, curl=0.3 if tuft else 0.15, rng=rng, lift=0.22))
            refs.append(n_)
    dark_ = rng.random(len(strands)) < 0.16
    btone = np.clip(rng.normal(0.68, 0.14, len(strands)), 0.35, 0.95) * np.where(dark_, 0.50, 1.0)
    out["Brows"] = ribbons(strands, 0.00017, rng, 0.08, refs, [(t, t, t * 0.98) for t in btone], spread=0.55)

    # ---- eyelashes from the lash helper rows of the base mesh (CC0 data used only as positions)
    strands, refs = [], []
    for side, e, k1, k2 in ((1, eL, "l_eyelashes_1", "l_eyelashes_2"), (-1, eR, "r_eyelashes_1", "r_eyelashes_2")):
        for key, count, length, up in ((k2, 44, 0.0085, True), (k1, 20, 0.0042, False)):
            H = lashes[key]
            dist = np.linalg.norm(H - e, axis=1)
            roots = H[dist < np.percentile(dist, 55)]
            roots = roots[np.argsort(roots[:, 0])]
            for _ in range(count):
                t = rng.random()
                pidx = t * (len(roots) - 1)
                i0 = int(pidx)
                r_ = roots[i0] * (1 - (pidx - i0)) + roots[min(i0 + 1, len(roots) - 1)] * (pidx - i0)
                r_ = r_ + np.array([0.0, 0.0, 0.0004])  # grow from the front edge of the margin
                outward = unit(r_ - e)
                d0 = outward * (1.0 if up else 0.7) + np.array([0, 0.9 if up else -0.7, 0.0]) + np.array([0, 0, 0.5])
                d0[0] *= 0.6
                n_ = unit(np.array([0, 0.3 if up else -0.3, 1.0]))
                strands.append(make_strand(r_, n_, unit(d0), length * rng.uniform(0.55, 1.2), 5, gravity=-0.35 if up else 0.1,
                                           curl=0.15, rng=rng, lift=0.0))
                refs.append(np.array([side * 1.0, 0, 0]))
    out["Lashes"] = ribbons(strands, 0.00042, rng, 0.2, refs, spread=0.35)

    smooth = lambda a_, b_, x_: np.clip((x_ - a_) / (b_ - a_), 0, 1) ** 2 * (3 - 2 * np.clip((x_ - a_) / (b_ - a_), 0, 1))
    X, Y, Z = head_v[:, 0], head_v[:, 1], head_v[:, 2]
    # Mouth line measured on the final mesh (lips_solid centre 0.7177, subnasale 0.7313): the teeth joint sits 1.55 cm above it.
    my = joints["helper-upper-teeth"][1] - 0.0155
    ear = (np.abs(X) > 0.062) & (np.hypot(Z - (ez - 0.075), Y - (ey - 0.017)) < 0.046)

    def tone_for(n_, dark=0.10, mean=0.68):
        t_ = np.clip(rng.normal(mean, 0.16, n_), 0.35, 1.0)
        t_ = np.where(rng.random(n_) < dark, t_ * 0.55, t_)
        warm = rng.random(n_) < 0.12
        return [(t, t * 0.99, t * (0.86 if w else 0.95)) for t, w in zip(t_, warm)]

    # ---- scalp hair: tousled white hair from the hairline back, longer at the sides
    hl = ey + 0.064 - 0.030 * smooth(0.05, 0.078, np.abs(X))
    scalp = ((Y > hl - 0.014) | ((Z < ez - 0.05) & (Y > ey - 0.07))) & ~ear & (Z < ez + 0.10)
    cand = np.nonzero(scalp)[0]
    # gradual hairline: dense from 3.5 cm above it, thin in the last centimetres, a few single hairs below it
    d_hl = Y[cand] - hl[cand]
    front_zone = (Z[cand] > ez - 0.05) & (Y[cand] < hl[cand] + 0.035)
    p_hl = np.where(d_hl < 0, 0.05, 0.12 + 0.88 * smooth(0.0, 0.035, d_hl))
    cand = cand[~front_zone | (rng.random(len(cand)) < p_hl)]
    ear_d = np.hypot(Z - (ez - 0.075), Y - (ey - 0.017))
    cand = cand[rng.random(len(cand)) > smooth(0.062, 0.046, ear_d[cand]) * (np.abs(X[cand]) > 0.05)]  # ragged, not hard-edged, hair line above the ear
    pick = rng.choice(cand, size=min(80000, 6 * len(cand)), replace=True)
    centre = np.array([0.0, ey + 0.015, ez - 0.045])
    strands, refs = [], []
    def hclump(r):
        k = tuple(np.floor(r / 0.010).astype(int))
        g = np.random.default_rng((abs(hash(k)) + 17) % (2**32))
        return g.standard_normal(3), g.uniform(0.65, 1.35)
    for i in pick:
        r_, n_ = head_v[i] + rng.standard_normal(3) * 0.0012, vn[i]
        cv, cl = hclump(r_)
        fly = rng.random() < 0.008
        out_d = unit(np.array([r_[0] - centre[0], 0.0, r_[2] - centre[2]]))
        flow = unit(out_d * 0.55 + np.array([0, -1.0, 0]) * 0.45 + cv * 0.55 + rng.standard_normal(3) * (0.45 if fly else 0.10))
        side = smooth(0.04, 0.085, abs(r_[0])) + smooth(ez - 0.02, ez - 0.07, r_[2])
        ln = rng.uniform(0.026, 0.058) * cl * (1.0 + 0.6 * min(side, 1.0)) * (1.25 if fly else 1.0)
        if rng.random() < 0.33:
            ln *= 0.5  # dense short undercoat so the scalp does not show through
        front = smooth(ez - 0.02, ez + 0.03, r_[2]) * smooth(ey + 0.05, ey + 0.09, r_[1]) * (1 - smooth(0.0, 0.05, abs(r_[0])))
        strands.append(make_strand(r_, n_, flow, ln * (1 - 0.35 * front), 6, gravity=1.0 - 0.45 * front, curl=0.55, rng=rng, lift=0.35))
        refs.append(n_)
    strands = push_out(strands, tree, head_v, vn)
    out["Hair"] = ribbons(strands, 0.00028, rng, 0.07, refs, tone_for(len(strands), 0.12, 0.60))

    # ---- beard and moustache
    edge = my + 0.010 + 0.026 * smooth(0.03, 0.09, np.abs(X))
    cheek = (Y < edge) & (np.abs(X) < 0.092) & (Z > ez - 0.075) & (Y > my - 0.01 - 0.0 * X) & True
    lower = (Y < my + 0.004) & (Y > 0.652) & (np.abs(X) < 0.085) & (Z > ez - 0.075) & (vn[:, 2] > -0.2)
    mous = (Y > my + 0.002) & (Y < my + 0.0165) & (np.abs(X) < 0.031) & (Z > ez - 0.01) & (vn[:, 1] < 0.9)
    lips = (np.abs(X) < 0.029) & (Y > my - 0.0135) & (Y < my + 0.006)
    nostril = (Y > my + 0.016) & (np.abs(X) < 0.02) & (vn[:, 1] < -0.2)
    beard = ((cheek & (Y < my + 0.04)) | lower | mous) & ~lips & ~nostril & ~ear & (Y < ey - 0.03)
    beard |= mous & ~nostril
    beard &= ~((np.abs(X) < 0.06) & (Y > my + 0.0175))  # nothing on the nose and its flanks
    cand = np.nonzero(beard)[0]
    # thin out towards the upper edge of the cheeks and the neck
    prob = (1 - 0.92 * smooth(edge[cand] - 0.03, edge[cand], Y[cand]) * smooth(0.035, 0.055, np.abs(X[cand]))) * (0.45 + 0.55 * smooth(0.652, 0.69, Y[cand]))
    cand = cand[rng.random(len(cand)) < prob]
    print('beard cand', len(cand), 'cheek', int(cheek.sum()), 'lower', int(lower.sum()), 'mous', int(mous.sum()))
    pick = rng.choice(cand, size=min(90000, 4 * len(cand)), replace=True)
    strands, refs = [], []
    def clump_vec(r):
        # strands of one ~7 mm cell share a random direction/length factor (wiry, clumped beard)
        k = tuple(np.floor(r / 0.007).astype(int))
        g = np.random.default_rng(abs(hash(k)) % (2**32))
        return g.standard_normal(3), g.uniform(0.6, 1.5)
    for pi_, i in enumerate(pick):
        if abs(X[i]) > 0.04 and Y[i] > edge[i] - 0.004 and rng.random() < 0.8:
            continue
        under = pi_ % 3 == 0  # every third strand is a short dense undercoat that hides the skin
        r_, n_ = head_v[i] + rng.standard_normal(3) * 0.0012, vn[i]
        cv, cl = clump_vec(r_)
        if (r_[1] > my + 0.006) and abs(r_[0]) < 0.032 and rng.random() > 0.35 + 0.65 * (1 - smooth(0.016, 0.032, abs(r_[0]))):
            continue  # soft edge of the moustache
        is_m = (r_[1] > my + 0.006) and abs(r_[0]) < 0.032
        low = smooth(my - 0.005, 0.67, r_[1])  # 0 near the mouth, 1 at the chin and below
        if is_m:
            flow = unit(np.array([np.sign(r_[0] + 1e-6) * 0.7, -0.6, 0.35]) + cv * 0.25 + rng.standard_normal(3) * 0.12)
            ln = rng.uniform(0.008, 0.017) * cl
        else:
            flow = unit(np.array([np.sign(r_[0] + 1e-6) * 0.25 * (1 - low), -1.0, 0.18 + 0.2 * low]) + cv * 0.45 + rng.standard_normal(3) * 0.16)
            ln = (rng.uniform(0.006, 0.014) * (1 - low) + rng.uniform(0.016, 0.038) * low) * cl * (1.5 if rng.random() < 0.07 else 1.0)
        strands.append(make_strand(r_, n_, flow, ln * rng.uniform(0.55, 1.45) * (0.35 if under else 1.0), 4, gravity=0.3, curl=1.0, rng=rng, lift=0.5))
        refs.append(n_)
    # No hair on the nose or its flanks, whatever the emitter did: drop strands whose root or any point lies there.
    def in_nose(p):  # hard box: the nose bridge and the nostril flanks, never any hair
        return (np.abs(p[..., 0]) < 0.06) & (p[..., 1] > my + 0.0175) & (p[..., 2] > ez - 0.01)
    def fade_w(p):  # soft ragged fade at the upper edge of the moustache and on the cheeks beside the nose
        w_ = smooth(my + 0.012, my + 0.030, p[..., 1]) * smooth(0.09, 0.05, np.abs(p[..., 0])) * (p[..., 2] > ez - 0.03)
        return float(w_.max())
    strands = push_out(strands, tree, head_v, vn, 0.0012)
    keep = [i for i, s_ in enumerate(strands) if not in_nose(s_).any() and rng.random() >= fade_w(s_) ** 0.8]
    strands = [strands[i] for i in keep]
    refs = [refs[i] for i in keep]
    print("beard strands %d, with a root or point in the nose box: %d" % (len(strands), sum(int(in_nose(s_).any()) for s_ in strands)))
    out["Beard"] = ribbons(strands, 0.00026, rng, 0.08, refs, tone_for(len(strands), 0.12))
    return out


def tear_lines(joints, lashes, radius=0.00017, seg=5, prefix="TearLine", back=0.0, gaps=True):
    """Thin tubes along the lid margins (upper row inner->outer, lower row outer->inner): the wet rim / tear meniscus.
    Positions come from the lash helper rows of the base mesh. Returns dict name -> (verts, faces)."""
    out = {}
    for side, e, k1, k2, nm in ((1, np.array(joints["joint-l-eye"]), "l_eyelashes_1", "l_eyelashes_2", prefix + "_L"),
                                (-1, np.array(joints["joint-r-eye"]), "r_eyelashes_1", "r_eyelashes_2", prefix + "_R")):
        def margin(H):
            d = np.linalg.norm(H - e, axis=1)
            r = H[d < np.percentile(d, 50)]
            r = r[np.argsort(r[:, 0])]
            # low-order fit along x: the helper rows are jagged, the lid margin is not
            if len(r) > 6:
                xs = np.linspace(r[0, 0], r[-1, 0], 28)
                r = np.stack([xs, np.polyval(np.polyfit(r[:, 0], r[:, 1], 4), xs), np.polyval(np.polyfit(r[:, 0], r[:, 2], 4), xs)], 1)
            return r
        up = margin(lashes[k2])
        lo = margin(lashes[k1])[::-1]
        loop = np.concatenate([up, lo])
        loop = loop - np.array([0.0, 0.0, back])  # a thick rim sits partly behind the margin line
        V, F = [], []
        n_pts = len(loop)
        t = unit(np.gradient(loop, axis=0))
        for i in range(n_pts):
            a = unit(np.cross(t[i], np.array([0, 0, 1.0])))
            b = unit(np.cross(t[i], a))
            for j in range(seg):
                ang = 2 * np.pi * j / seg
                V.append(loop[i] + (a * np.cos(ang) + b * np.sin(ang)) * radius)
        grng = np.random.default_rng(31 + side)
        gap = np.zeros(n_pts, bool)
        for _ in range(4 if gaps else 0):  # the wet line is partly broken, not a closed wire
            g0 = int(grng.integers(0, n_pts - 5))
            gap[g0:g0 + int(grng.integers(3, 7))] = True
        for i in range(n_pts - 1):
            if gap[i]:
                continue
            for j in range(seg):
                a0, a1 = i * seg + j, i * seg + (j + 1) % seg
                F.append((a0, a1, a1 + seg))
                F.append((a0, a1 + seg, a0 + seg))
        out[nm] = (np.array(V), np.array(F))
    return out


def caruncles(joints, lashes):
    """Centres (glTF space) of the lacrimal caruncle at the inner corner of each eye."""
    out = {}
    for side, nm, e, k2 in ((1, "Caruncle_L", np.array(joints["joint-l-eye"]), "l_eyelashes_2"),
                            (-1, "Caruncle_R", np.array(joints["joint-r-eye"]), "r_eyelashes_2")):
        H = lashes[k2]
        inner = H[np.argmin(np.abs(H[:, 0]))]  # the corner nearest the nose: smallest |x| of the whole upper-lid row
        out[nm] = inner + (e - inner) * 0.28 + np.array([0.0, -0.0003, -0.0014])
    return out


def lid_rims(joints, lashes, seed=41):
    """Lid margins as flat, uneven pink bands (1-2 mm wide) that face into the eye opening, with a sharp back edge. Upper lid:
    from the margin line down and back, lower lid: up and back. Returns dict name -> (verts, faces)."""
    out = {}
    rng = np.random.default_rng(seed)
    for side, e, k1, k2, nm in ((1, np.array(joints["joint-l-eye"]), "l_eyelashes_1", "l_eyelashes_2", "LidRim_L"),
                                (-1, np.array(joints["joint-r-eye"]), "r_eyelashes_1", "r_eyelashes_2", "LidRim_R")):
        def margin(H):
            d = np.linalg.norm(H - e, axis=1)
            r = H[d < np.percentile(d, 50)]
            r = r[np.argsort(r[:, 0])]
            xs = np.linspace(r[0, 0], r[-1, 0], 30)
            return np.stack([xs, np.polyval(np.polyfit(r[:, 0], r[:, 1], 4), xs), np.polyval(np.polyfit(r[:, 0], r[:, 2], 4), xs)], 1)
        V, F = [], []
        for row, ydir in ((margin(lashes[k2]), -1.0), (margin(lashes[k1]), 1.0)):
            n_ = len(row)
            ph = rng.random(3) * 6.28
            tt = np.linspace(0, 1, n_)
            wid = 0.00115 + 0.0006 * (0.5 + 0.5 * np.sin(tt * 17 + ph[0])) * (0.6 + 0.4 * np.sin(tt * 5 + ph[1]))
            wid *= np.sin(np.pi * np.clip(tt, 0.02, 0.98)) ** 0.5  # narrows into the corners
            base = len(V)
            for i in range(n_):
                back = unit(np.array([0.0, ydir * 1.0, -0.45]))
                V.append(row[i] + np.array([0.0, 0.0, 0.00015]))
                V.append(row[i] + back * wid[i] + np.array([0.0, 0.0, 0.00015]))
            for i in range(n_ - 1):
                a = base + 2 * i
                F.append((a, a + 1, a + 3))
                F.append((a, a + 3, a + 2))
        out[nm] = (np.array(V), np.array(F))
    return out
