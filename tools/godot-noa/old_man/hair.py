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


def strand_occlusion(hv, k=0.03, centre=(0.0, 0.775, 0.02), cell=0.003, steps=8):
    """Occlusion for StrandHairMaterial (COLOR.a = exp(-tau), 1 open, 0 buried). Vertices come in ribbon pairs (2p, 2p+1); both get the same value.
    tau = k * sum over `steps` samples of 3 mm, starting at the cross-section midpoint and going away from the head centre, of the number of
    cross-section midpoints in the 3 mm grid cell at the sample. Same recipe as the hair thread's _strand_occlusion()."""
    m = (hv[0::2] + hv[1::2]) * 0.5
    d = m - np.asarray(centre)
    d /= np.linalg.norm(d, axis=1, keepdims=True) + 1e-12
    def key(q):
        c = np.floor(q / cell).astype(np.int64) + 4096
        return (c[:, 0] * 8192 + c[:, 1]) * 8192 + c[:, 2]
    uk, cnt = np.unique(key(m), return_counts=True)
    tau = np.zeros(len(m))
    for i in range(1, steps + 1):
        kk = key(m + d * cell * i)
        pos = np.searchsorted(uk, kk)
        pos[pos >= len(uk)] = len(uk) - 1
        tau += np.where(uk[pos] == kk, cnt[pos], 0)
    a = np.exp(-k * tau)
    return np.repeat(a, 2)


def build_all(head_v, head_t, joints, lashes, seed=5, beard_style="full", loose_hair=320, beard_density=1.0, beard_width=0.00027):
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
        for _ in range(620):
            u = rng.random() ** 0.85
            cx = s * (0.0105 + 0.045 * u)
            cy = ey + 0.0185 + 0.0105 * np.sin(np.pi * min(u * 0.92, 1)) - 0.010 * u * u
            th = 0.0085 * (1 - 0.5 * u) + 0.0020
            off = (rng.random() - 0.5) * 2 * th
            # find surface: z guess from eyeball front plus brow ridge
            r_, n_ = surf((cx, cy + off), ez + 0.03)
            tuft = rng.random() < 0.09  # wild long old-man brow hairs, mostly in the outer half and sweeping up/out
            # follow the brow arch: tangent of the centre line (rises over the inner third, falls outside), hairs a little off it, inner ones steeper
            dcy = 0.0105 * np.pi * 0.92 * np.cos(np.pi * min(u * 0.92, 1)) - 0.020 * u
            ang_t = np.degrees(np.arctan2(dcy, 0.045))
            ang = np.radians(ang_t + 24 * (1 - u) ** 2 - 6 * u + rng.normal(0, 9) + (12 if tuft else 0))
            d0 = np.array([s * np.cos(ang), np.sin(ang), 0.0])
            ln = rng.uniform(0.0070, 0.0125) * (rng.uniform(1.4, 1.8) if tuft else 1.0)
            strands.append(make_strand(r_, n_, d0, ln, 6, gravity=0.03 if tuft else 0.06, curl=0.22 if tuft else 0.08, rng=rng, lift=0.10 if tuft else 0.05))
            refs.append(n_)
    dark_ = rng.random(len(strands)) < 0.30
    btone = np.clip(rng.normal(0.58, 0.18, len(strands)), 0.28, 0.92) * np.where(dark_, 0.55, 1.0)
    out["Brows"] = ribbons(strands, 0.00010, rng, 0.06, refs, [(t, t, t * 0.98) for t in btone], spread=0.55)

    # ---- eyelashes from the lash helper rows of the base mesh (CC0 data used only as positions)
    strands, refs = [], []
    for side, e, k1, k2 in ((1, eL, "l_eyelashes_1", "l_eyelashes_2"), (-1, eR, "r_eyelashes_1", "r_eyelashes_2")):
        for key, count, length, up in ((k2, 30, 0.0082, True), (k1, 34, 0.0052, False)):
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
    out["Lashes"] = ribbons(strands, 0.00030, rng, 0.2, refs, spread=0.35)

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

    # ---- scalp hair: receding hairline with deep temples, thin on top (scalp shows), combed back; fuller at the sides and back
    ax_ = np.abs(X)
    wob0 = lambda x_, z_: 0.5 * np.sin(x_ * 130 + 1.7) * np.sin(z_ * 95 + 0.3) + 0.5 * np.sin(x_ * 53 + z_ * 71)
    hl = 0.005 * wob0(X, Z) + ey + 0.082 + 0.016 * smooth(0.012, 0.05, ax_) * (1 - smooth(0.052, 0.078, ax_)) - 0.046 * smooth(0.064, 0.088, ax_)
    scalp = ((Y > hl - 0.010) | ((Z < ez - 0.025) & (Y > ey - 0.07))) & ~ear & (Z < ez + 0.10)
    cand = np.nonzero(scalp)[0]
    only_side = ~(Y[cand] > hl[cand] - 0.010)
    cand = cand[~only_side | (rng.random(len(cand)) < 0.85 * smooth(ez - 0.008, ez - 0.075, Z[cand]) ** 1.2)]   # soft front edge of the sideburn / temple hair
    # gradual hairline: dense from 3.5 cm above it, thin in the last centimetres, a few single hairs below it
    d_hl = Y[cand] - hl[cand]
    p_hl = np.where(d_hl < 0, 0.04, 0.10 + 0.90 * smooth(0.0, 0.050, d_hl) ** 1.3)
    fz = smooth(ez - 0.066, ez - 0.040, Z[cand]) * smooth(hl[cand] + 0.062, hl[cand] + 0.045, Y[cand])   # soft zone instead of a hard edge at the temple
    cand = cand[rng.random(len(cand)) < 1 - fz * (1 - p_hl)]
    ear_d = np.hypot(Z - (ez - 0.075), Y - (ey - 0.017))
    cand = cand[rng.random(len(cand)) > smooth(0.062, 0.046, ear_d[cand]) * (np.abs(X[cand]) > 0.05)]  # ragged, not hard-edged, hair line above the ear
    # thin on top: the crown and the top of the head keep only part of their hairs, in patches (the scalp shows between)
    topw = smooth(0.30, 0.70, vn[cand, 1]) * smooth(0.075, 0.04, ax_[cand])
    patch = 0.5 + 0.5 * np.sin(X[cand] * 190 + 1.3) * np.sin(Z[cand] * 150 + 0.4) * np.sin(Y[cand] * 120 + 2.0)
    keep_p = 1 - topw * (0.62 + 0.25 * patch)
    cand = cand[rng.random(len(cand)) < keep_p]
    pick = rng.choice(cand, size=min(115000, 8 * len(cand)), replace=True)
    centre = np.array([0.0, ey + 0.015, ez - 0.045])
    strands, refs = [], []
    ctones_ = []
    def hclump(r):
        k = tuple(np.floor(r / 0.009).astype(int))          # clumps (locks) about 9 mm wide
        g = np.random.default_rng((abs(hash(k)) + 17) % (2**32))
        return g.standard_normal(3), g.uniform(0.6, 1.4), g.uniform(0.75, 1.15), g.random() < 0.13   # direction, length, tone, gap (a parting between two locks)
    back_ = np.array([0.0, 0.0, -1.0])
    for i in pick:
        r_, n_ = head_v[i] + rng.standard_normal(3) * 0.0012, vn[i]
        cv, cl, ctn, gap = hclump(r_)
        # e: 0 at the border of the hair area (hairline, temple, ear), 1 deep inside; near the border hairs are shorter and their roots point every which way
        e_top = smooth(0.0, 0.040, r_[1] - hl[i]) if r_[1] > hl[i] - 0.010 else 1.0
        e_sid = smooth(ez - 0.060, ez - 0.020, r_[2]) if not (r_[1] > hl[i] - 0.010) else 1.0
        e_ear = smooth(0.044, 0.080, ear_d[i]) if abs(r_[0]) > 0.05 else 1.0
        e_i = float(min(e_top, e_sid, e_ear))
        if gap and rng.random() < 0.7:
            continue
        fly = rng.random() < 0.006
        out_d = unit(np.array([r_[0] - centre[0], 0.0, r_[2] - centre[2]]))
        topf = smooth(0.30, 0.70, vn[i, 1])
        down = np.array([0, -1.0, 0])
        side_flow = unit(out_d * 0.55 + down * 0.45 + back_ * 0.25)
        comb = unit(back_ * 1.0 + np.array([-0.16 + 0.12 * np.clip(r_[0] / 0.05, -1, 1) + rng.normal(0, 0.05), 0.0, 0.0]) + down * 0.12)   # combed back and a little to one side: no parting line
        flow = unit(comb * topf + side_flow * (1 - topf) + cv * 0.40 + rng.standard_normal(3) * (0.45 if fly else 0.10 + 0.55 * (1 - e_i) ** 1.5))
        side = smooth(0.04, 0.085, abs(r_[0])) + smooth(ez - 0.02, ez - 0.07, r_[2])
        ln = rng.uniform(0.030, 0.052) * cl * (1.0 + 0.5 * min(side, 1.0)) * (1.2 if fly else 1.0) * (0.30 + 0.70 * e_i)
        if rng.random() < 0.25 and topf < 0.5:
            ln *= 0.5  # short undercoat at the sides and back only
        flat = topf > 0.15 or vn[i, 2] > 0.35   # top and forehead side: the hair lies on the scalp, no arcs standing off
        strands.append(make_strand(r_, n_, flow, ln, 6, gravity=(0.30 if flat else 0.55 - 0.25 * topf), curl=0.25, rng=rng, lift=(0.015 if flat else 0.10 + 0.15 * (1 - topf))))
        refs.append(n_)
        ctones_.append(ctn)
    n_main = len(strands)
    # loose silver strands standing off the head (Cycles reference): few, long, bright, a bit wavy, mostly on top and at the sides
    for i in rng.choice(cand, size=min(loose_hair, len(cand)), replace=False):
        r_, n_ = head_v[i] + rng.standard_normal(3) * 0.0012, vn[i]
        out_d = unit(np.array([r_[0] - centre[0], 0.0, r_[2] - centre[2]]))
        flow = unit(n_ * 0.6 + out_d * 0.35 + back_ * 0.35 + np.array([0, -0.25, 0]) + rng.standard_normal(3) * 0.35)
        strands.append(make_strand(r_, n_, flow, rng.uniform(0.028, 0.060), 7, gravity=0.40, curl=0.9, rng=rng, lift=0.30))
        refs.append(n_)
    # hair goes around and behind the ear instead of lying over it: points inside the ear disc (seen from the side) are pushed out radially
    ec = np.array([ez - 0.075, ey - 0.017])       # (z, y) centre of the ear in the face frame used above
    for si, st in enumerate(strands):
        for _it in range(2):
            dz_, dy_ = st[:, 2] - ec[0], st[:, 1] - ec[1]
            dd_ = np.hypot(dz_, dy_)
            m_ = (np.abs(st[:, 0]) > 0.052) & (dd_ < 0.052)
            if not m_.any():
                break
            k_ = (0.052 - dd_[m_]) / np.maximum(dd_[m_], 1e-4)
            st[m_, 2] += dz_[m_] * k_ * 1.0
            st[m_, 1] += dy_[m_] * k_ * 1.0
            st[m_, 0] += np.sign(st[m_, 0]) * 0.0025 * np.clip(k_, 0, 1)
        st[1:-1] = 0.25 * st[:-2] + 0.5 * st[1:-1] + 0.25 * st[2:]
    strands = push_out(strands, tree, head_v, vn)
    htones = [(t[0] * c_, t[1] * c_, t[2] * c_) for t, c_ in zip(tone_for(n_main, 0.10, 0.62), ctones_)] + [(t, t, t * 0.97) for t in np.clip(rng.normal(0.92, 0.06, len(strands) - n_main), 0.7, 1.0)]
    out["Hair"] = ribbons(strands, 0.00016, rng, 0.05, refs, htones)

    # ---- beard and moustache
    wob = lambda x_, z_: 0.5 * np.sin(x_ * 130 + 1.7) * np.sin(z_ * 95 + 0.3) + 0.5 * np.sin(x_ * 53 + z_ * 71)
    edge = my + 0.004 + 0.026 * smooth(0.03, 0.09, np.abs(X)) + 0.007 * wob(X, Z)   # soft, irregular cheek line
    cheek = (Y < edge) & (np.abs(X) < 0.092) & (Z > ez - 0.075) & (Y > my - 0.01 - 0.0 * X) & True
    lower = (Y < my + 0.004) & (Y > 0.652) & (np.abs(X) < 0.085) & (Z > ez - 0.075) & (vn[:, 2] > -0.2)
    mous = (Y > my + 0.0085) & (Y < my + 0.0175 + 0.0025 * wob(X * 2.3, Z)) & (np.abs(X) < 0.031) & (Z > ez - 0.01) & (vn[:, 1] < 0.9)
    # vermilion of both lips: a lens whose corners sag; lipr = normalised distance from its middle line (< 1 inside). Inside 0.7 nothing grows,
    # between 0.7 and 1.5 only a few single hairs cross the edge (density falls off gradually), beyond it the beard is full.
    _ax = np.abs(X) / 0.037
    _h = 0.0090 * np.clip(1 - _ax ** 2, 0.02, 1) ** 0.6
    lipr = np.where(_ax < 1.0, np.abs(Y - (my - 0.0005 - 0.0020 * _ax ** 2)) / np.maximum(_h, 1e-4) * (1 + 0.18 * wob(X * 1.9, Z)), 9.0)
    lips = lipr < 0.7
    nostril = (Y > my + 0.016) & (np.abs(X) < 0.02) & (vn[:, 1] < -0.2)
    beard = ((cheek & (Y < my + 0.04)) | lower | mous) & ~lips & ~nostril & ~ear & (Y < ey - 0.03)
    beard |= mous & ~nostril
    mous_sp = (Y > my + 0.0175) & (Y < my + 0.027) & (np.abs(X) < 0.031) & (Z > ez - 0.01) & ~nostril & (vn[:, 1] < 0.9)   # single hairs on the skin above the moustache
    beard |= mous_sp & (rng.random(len(Y)) < 0.10)
    beard &= ~((np.abs(X) < 0.034) & (Y > my + 0.0215 + 0.0040 * np.sin(X * 410 + 0.7) * np.sin(X * 170 + 2.1)) & (Z > ez + 0.02))  # nothing on the nose and its flanks (ragged lower limit: the old straight cut showed)
    cand = np.nonzero(beard)[0]
    # thin out towards the upper edge of the cheeks and the neck
    prob = min(0.97, 0.85 * beard_density) * (1 - 0.97 * smooth(edge[cand] - 0.042, edge[cand], Y[cand]) ** 0.8 * smooth(0.030, 0.050, np.abs(X[cand]))) * (0.40 + 0.60 * smooth(0.652, 0.69, Y[cand])) * (0.75 + 0.25 * wob(X[cand] * 1.7, Z[cand]))
    cand = cand[rng.random(len(cand)) < prob]
    print('beard cand', len(cand), 'cheek', int(cheek.sum()), 'lower', int(lower.sum()), 'mous', int(mous.sum()))
    stub = beard_style == "stubble"
    pick = rng.choice(cand, size=min(170000 if stub else int(90000 * beard_density), (9 if stub else int(4 * beard_density)) * len(cand)), replace=True)
    strands, refs = [], []
    def clump_vec(r):
        # strands of one ~7 mm cell share a random direction/length factor (wiry, clumped beard)
        k = tuple(np.floor((r + np.array([0.0035, 0.0, 0.0])) / 0.007).astype(int))   # cells offset so that x = 0 is not a cell border
        g = np.random.default_rng(abs(hash(k)) % (2**32))
        return g.standard_normal(3), g.uniform(0.6, 1.5)
    def clump_dens(r):   # patchy density: some 9 mm cells are nearly bare
        k = tuple(np.floor(r / 0.009).astype(int))
        return np.random.default_rng((abs(hash(k)) + 5) % (2**32)).uniform(0.15 + 0.2 * (beard_density - 1.0) / 0.4, 1.0) ** 0.7
    for pi_, i in enumerate(pick):
        if abs(X[i]) > 0.04 and Y[i] > edge[i] - 0.004 and rng.random() < 0.8:
            continue
        moust_zone = head_v[i][1] > my + 0.006 and abs(head_v[i][0]) < 0.032
        if not stub and not moust_zone and rng.random() > clump_dens(head_v[i]):   # the moustache stays dense (its thin parts showed the dark stubble tint of the skin)
            continue
        if lipr[i] < 1.5 and rng.random() > smooth(0.7, 1.5, lipr[i]) ** 1.3 * 0.9:   # soft edge at the lips, single hairs cross it
            continue
        under = pi_ % 3 == 0  # every third strand is a short dense undercoat that hides the skin
        r_, n_ = head_v[i] + rng.standard_normal(3) * 0.0012, vn[i]
        cv, cl = clump_vec(r_)
        if (r_[1] > my + 0.006) and abs(r_[0]) < 0.032 and rng.random() > 0.35 + 0.65 * (1 - smooth(0.016, 0.032, abs(r_[0]))):
            continue  # soft edge of the moustache
        is_m = (r_[1] > my + 0.006) and abs(r_[0]) < 0.032
        low = smooth(my - 0.005, 0.67, r_[1])  # 0 near the mouth, 1 at the chin and below
        if is_m:   # short moustache brushed sideways so the lips stay visible
            flow = unit(np.array([np.tanh(r_[0] / 0.007) * 1.0 + rng.normal(0, 0.15), -0.30, 0.10]) + cv * 0.20 + rng.standard_normal(3) * 0.12)
            ln = rng.uniform(0.005, 0.009) * cl
        else:
            flow = unit(np.array([np.sign(r_[0] + 1e-6) * 0.25 * (1 - low), -1.0, 0.12 + 0.12 * low]) + cv * 0.55 + rng.standard_normal(3) * 0.14)
            ln = (rng.uniform(0.005, 0.011) * (1 - low) + rng.uniform(0.014, 0.030) * low) * cl * (1.3 if rng.random() < 0.05 else 1.0)
        if stub:   # three-day stubble: 1.5-3.5 mm, almost upright, no clumps
            flow = unit(np.array([0.0, -0.7, 0.0]) + n_ * 0.6 + rng.standard_normal(3) * 0.25)
            ln = rng.uniform(0.0015, 0.0035)
            strands.append(make_strand(r_, n_, flow, ln, 4, gravity=0.0, curl=0.3, rng=rng, lift=0.6))
            refs.append(n_)
            continue
        ln_s = ln * rng.uniform(0.55, 1.45) * (0.35 if under else 1.0)
        cu_ = float(rng.choice([0.7, 1.1, 1.9, 2.8], p=[0.30, 0.35, 0.22, 0.13]))   # straight, wavy, curly, frizzy
        strands.append(make_strand(r_, n_, flow, ln_s, 5 if ln_s > 0.016 else 4, gravity=0.3, curl=cu_, rng=rng, lift=0.5))
        refs.append(n_)
    # No hair on the nose or its flanks, whatever the emitter did: drop strands whose root or any point lies there.
    def in_nose(p):  # hard box: the nose bridge and the nostril flanks, never any hair
        return (np.abs(p[..., 0]) < 0.034) & (p[..., 1] > my + 0.0215 + 0.0040 * np.sin(p[..., 0] * 410 + 0.7) * np.sin(p[..., 0] * 170 + 2.1)) & (p[..., 2] > ez + 0.02)
    def fade_w(p):  # soft ragged fade at the upper edge of the moustache and on the cheeks beside the nose
        w_ = smooth(my + 0.012, my + 0.030, p[..., 1]) * smooth(0.09, 0.05, np.abs(p[..., 0])) * (p[..., 2] > ez - 0.03)
        return float(w_.max())
    strands = push_out(strands, tree, head_v, vn, 0.0012)
    keep = [i for i, s_ in enumerate(strands) if not in_nose(s_).any() and rng.random() >= 0.93 * fade_w(s_) ** 0.8]
    strands = [strands[i] for i in keep]
    refs = [refs[i] for i in keep]
    print("beard strands %d, with a root or point in the nose box: %d" % (len(strands), sum(int(in_nose(s_).any()) for s_ in strands)))
    # tone: clumps differ (white, grey, a few dark ones), the moustache is a little yellowed
    tones = tone_for(len(strands), 0.14, 0.64)
    ctone = []
    for s_, t_ in zip(strands, tones):
        g_ = np.random.default_rng(abs(hash(tuple(np.floor((s_[0] + np.array([0.0045, 0.0, 0.0])) / 0.009).astype(int)))) % (2**32))
        k_ = 0.85 + 0.25 * g_.random()
        yel = 0.10 * float((s_[0][1] > my + 0.004) and abs(s_[0][0]) < 0.032)
        ctone.append((min(t_[0] * k_, 1.0), min(t_[1] * k_ * (1 - 0.3 * yel), 1.0), min(t_[2] * k_ * (1 - yel), 1.0)))
    out["Beard"] = ribbons(strands, beard_width, rng, 0.08, refs, ctone, spread=0.55)   # fine and coarse hairs mixed
    return out


def _robust_poly(x, y, deg=4, thr=0.0012, its=4):
    """Polynomial fit that drops outliers (corner points of the lid margin that belong to the other row)."""
    c = np.polyfit(x, y, deg)
    for _ in range(its):
        res = np.abs(np.polyval(c, x) - y)
        k = res < max(thr, np.percentile(res, 60))
        if k.sum() < deg + 3:
            break
        c = np.polyfit(x[k], y[k], deg)
    return c


def _margin_rows(lashes, k1, k2, e, n=30, x_limit=0.0068):
    """Upper and lower lid-margin curves (glTF space), both over the same x range (+-x_limit around the eye): the helper rows are jagged
    and their corner points belong to neither row, so a polynomial through them swung across the sclera (thin pink lines)."""
    rows = []
    for H in (lashes[k2], lashes[k1]):
        d = np.linalg.norm((H - e)[:, :2], axis=1)       # distance in the image plane only (the eye depth must not matter)
        r = H[d < np.percentile(d, 50)]
        rows.append(r[np.argsort(r[:, 0])])
    lo_x = max(rows[0][0, 0], rows[1][0, 0], e[0] - x_limit)
    hi_x = min(rows[0][-1, 0], rows[1][-1, 0], e[0] + x_limit)
    xs = np.linspace(lo_x, hi_x, n)
    return [np.stack([xs, np.polyval(_robust_poly(r[:, 0], r[:, 1]), xs), np.polyval(_robust_poly(r[:, 0], r[:, 2]), xs)], 1) for r in rows]


def tear_lines(joints, lashes, radius=0.00017, seg=5, prefix="TearLine", back=0.0, gaps=True):
    """Thin tubes along the lid margins (upper row inner->outer, lower row outer->inner): the wet rim / tear meniscus.
    Positions come from the lash helper rows of the base mesh. Returns dict name -> (verts, faces)."""
    out = {}
    for side, e, k1, k2, nm in ((1, np.array(joints["joint-l-eye"]), "l_eyelashes_1", "l_eyelashes_2", prefix + "_L"),
                                (-1, np.array(joints["joint-r-eye"]), "r_eyelashes_1", "r_eyelashes_2", prefix + "_R")):
        up, lo = _margin_rows(lashes, k1, k2, e)
        loop = np.concatenate([up, lo[::-1]])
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
        gap[len(up) - 1] = True                           # no chord across the opening between the upper and the lower row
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
        _up, _lo = _margin_rows(lashes, k1, k2, e)
        V, F = [], []
        for row, ydir in ((_up, -1.0), (_lo, 1.0)):
            n_ = len(row)
            ph = rng.random(3) * 6.28
            tt = np.linspace(0, 1, n_)
            wid = 0.00115 + 0.0006 * (0.5 + 0.5 * np.sin(tt * 17 + ph[0])) * (0.6 + 0.4 * np.sin(tt * 5 + ph[1]))
            wid *= np.sin(np.pi * tt) ** 0.5  # narrows to nothing at both ends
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
        # wet line (tear meniscus) along the lower lid margin: a very thin glossy ribbon just inside the rim
        row = _lo
        n_ = len(row)
        tt = np.linspace(0, 1, n_)
        wid = 0.00055 * np.sin(np.pi * tt) ** 0.6
        V2, F2 = [], []
        back = unit(np.array([0.0, 1.0, -0.45]))
        for i in range(n_):
            V2.append(row[i] + np.array([0.0, 0.00020, 0.00030]))
            V2.append(row[i] + np.array([0.0, 0.00020, 0.00030]) + back * wid[i])
        for i in range(n_ - 1):
            F2.append((2 * i, 2 * i + 1, 2 * i + 3))
            F2.append((2 * i, 2 * i + 3, 2 * i + 2))
        out["WetLine_" + nm[-1]] = (np.array(V2), np.array(F2))
    return out
