"""Step 3: generate the skin texture set for the invented old man. Pure numpy/scipy, no photos, no external textures.

Layers (all at real scale, driven by 3D positions of the head, not by the UV layout):
  macro wrinkles   forehead lines, glabella, crow's feet, eye bags, marionette lines, lip lines, neck folds  -> height map
  colour           melanin/haemoglobin variation, rosacea-like cheeks and nose, dark under-eye, lips, age spots,
                   broken capillaries, white stubble, bald scalp tint
  roughness        oily T-zone / dry cheeks / moist lips / shiny scalp
  detail tile      tileable pore + microrelief normal map (separate, tiled in the shader at 8 mm per tile)
Usage: python texgen.py <head_subdiv.npz> <mpfb data dir> <out dir> [--size 4096]
"""
import gzip
import json
import os
import sys
import time

import numpy as np
from PIL import Image
from scipy import ndimage as ndi

T0 = time.time()


def log(*a):
    print(f"[{time.time() - T0:6.1f}s]", *a, flush=True)


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def noise2d(n, cell, seed, octaves=1):
    """Smooth value noise in [0,1] over an n x n image with feature size `cell` pixels (fBm if octaves > 1)."""
    rng = np.random.default_rng(seed)
    out = np.zeros((n, n), np.float32)
    amp, tot = 1.0, 0.0
    for o in range(octaves):
        c = max(cell / 2 ** o, 2)
        g = int(n / c) + 4
        base = rng.random((g, g), dtype=np.float32)
        z = ndi.zoom(base, n / (g - 3), order=3, mode="reflect")[:n, :n]
        if z.shape != (n, n):
            z = np.pad(z, ((0, n - z.shape[0]), (0, n - z.shape[1])), mode="edge")
        out += amp * z
        tot += amp
        amp *= 0.5
    return np.clip(out / tot, 0, 1)


def rasterize(tris, tri_uv, attrs, n):
    """attrs: (V,k) per-vertex attributes. Returns image (n,n,k) float32 and triangle id map (n,n) int32 (-1 = empty).
    Image row r = n - v*n (glTF top-left origin)."""
    k = attrs.shape[1]
    img = np.zeros((n, n, k), np.float32)
    tid = -np.ones((n, n), np.int32)
    px = tri_uv[..., 0] * n
    py = (1.0 - tri_uv[..., 1]) * n
    for t in range(len(tris)):
        x, y = px[t], py[t]
        x0, x1 = int(np.floor(x.min() - 0.5)), int(np.ceil(x.max() + 0.5))
        y0, y1 = int(np.floor(y.min() - 0.5)), int(np.ceil(y.max() + 0.5))
        x0, y0 = max(x0, 0), max(y0, 0)
        x1, y1 = min(x1, n - 1), min(y1, n - 1)
        if x1 < x0 or y1 < y0:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        d = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(d) < 1e-12:
            continue
        w0 = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / d
        w1 = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / d
        w2 = 1 - w0 - w1
        m = (w0 >= -1e-4) & (w1 >= -1e-4) & (w2 >= -1e-4)
        if not m.any():
            continue
        a = attrs[tris[t]]
        val = w0[..., None] * a[0] + w1[..., None] * a[1] + w2[..., None] * a[2]
        sub = img[y0:y1 + 1, x0:x1 + 1]
        sub[m] = val[m]
        tid[y0:y1 + 1, x0:x1 + 1][m] = t
    return img, tid


def vertex_normals(v, t):
    fn = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
    vn = np.zeros_like(v)
    for i in range(3):
        np.add.at(vn, t[:, i], fn)
    return vn / (np.linalg.norm(vn, axis=1, keepdims=True) + 1e-12)


def seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    l2 = dx * dx + dy * dy + 1e-12
    t = np.clip(((px - ax) * dx + (py - ay) * dy) / l2, 0, 1)
    return np.hypot(px - (ax + t * dx), py - (ay + t * dy)), t


def poly_dist(px, py, pts):
    best = np.full(px.shape, 1e9, np.float32)
    for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
        d, _ = seg_dist(px, py, ax, ay, bx, by)
        best = np.minimum(best, d)
    return best


def groove(d, width, depth):
    """Height profile (same units as depth) of a skin crease: V-ish groove with soft shoulders."""
    return -depth * np.exp(-(d / width) ** 2) + 0.22 * depth * np.exp(-((np.abs(d) - 2.3 * width) / (1.1 * width)) ** 2)


def regions_from_json(data_dir, names, quad_orig, tri_base_of_pix):
    out = {}
    for nme in names:
        d = json.load(gzip.open(os.path.join(data_dir, "uv_layers", nme + ".json.gz"), "rt"))
        ids = np.array([int(k) for k in d.keys()])
        lut = np.zeros(int(max(quad_orig.max(), ids.max())) + 1, bool)
        lut[ids] = True
        out[nme] = lut[quad_orig[tri_base_of_pix]]
    return out


# Pore/furrow recipes per skin region (cheeks: sparse round pores; nose: larger open pores without ridges;
# forehead: fine crossing lines with few pores).
TILE_KINDS = {
    "cheek": dict(furrow=0.008, density=1.5, radius=(0.07, 0.19), depth=0.080, cell=1.1),
    "nose": dict(furrow=0.0, density=1.6, radius=(0.14, 0.32), depth=0.13, cell=1.1),
    "fore": dict(furrow=0.020, density=0.5, radius=(0.07, 0.16), depth=0.055, cell=1.5),
}


def detail_tile(n=1024, tile_mm=8.0, seed=3, kind="cheek"):
    """Tileable skin micro relief: pores (pits) plus a network of fine furrows. Returns height (n,n) in mm."""
    rng = np.random.default_rng(seed)
    px_mm = tile_mm / n
    h = np.zeros((n, n), np.float32)
    # furrow network: periodic Voronoi edges, cells about 0.9 mm
    K = TILE_KINDS[kind]
    cells = int(round(tile_mm / K['cell']))
    pts = (np.stack(np.meshgrid(np.arange(cells), np.arange(cells), indexing="ij"), -1) + rng.random((cells, cells, 2)))
    gx = (np.arange(n) + 0.5) / n * cells
    X, Y = np.meshgrid(gx, gx, indexing="ij")
    f1 = np.full((n, n), 9.0, np.float32)
    f2 = np.full((n, n), 9.0, np.float32)
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            cx = (np.arange(cells)[:, None] + dx)
            cy = (np.arange(cells)[None, :] + dy)
            p = pts[(cx % cells), (cy % cells)] if False else None
            # neighbour cell points (wrapped), shifted back to unwrapped coordinates
            for i in range(cells):
                pass
    # vectorised version: loop over cells rather than pixels
    for i in range(cells):
        for j in range(cells):
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    ci, cj = (i + dx) % cells, (j + dy) % cells
                    p = pts[ci, cj] + np.array([(i + dx) - ci, (j + dy) - cj])
                    # only pixels within the 3x3 neighbourhood of cell (i,j)
                    pass
    # simpler (and fast enough at 1024^2): evaluate per pixel block with periodic padding
    gi = np.floor(X).astype(int)
    gj = np.floor(Y).astype(int)
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            ci, cj = (gi + dx) % cells, (gj + dy) % cells
            p = pts[ci, cj] + np.stack([(gi + dx) - ci, (gj + dy) - cj], -1)
            d = np.hypot(X - p[..., 0], Y - p[..., 1])
            lo = np.minimum(f1, d)
            f2 = np.minimum(f2, np.maximum(f1, d))
            f1 = lo
    edge = np.clip((f2 - f1) / 0.22, 0, 1)  # 0 on cell borders
    furrow = -(1 - edge) ** 2
    # pores: pits at jittered points, density ~ 2.2 per mm^2, radius 0.09 .. 0.17 mm
    npore = int(K['density'] * tile_mm ** 2)
    P = rng.random((npore, 2)) * n
    R = rng.uniform(K['radius'][0], K['radius'][1], npore) / px_mm
    A = rng.uniform(0.25, 1.0, npore) ** 1.5
    pit = np.zeros((n, n), np.float32)
    for (x, y), r, a in zip(P, R, A):
        s = int(r * 3) + 1
        xs = (np.arange(int(x) - s, int(x) + s + 1))
        ys = (np.arange(int(y) - s, int(y) + s + 1))
        xx, yy = np.meshgrid(xs, ys, indexing="ij")
        g = a * np.exp(-((xx + 0.5 - x) ** 2 + (yy + 0.5 - y) ** 2) / (2 * (r * 0.55) ** 2))
        pit[np.ix_(ys % n, xs % n)] = np.minimum(pit[np.ix_(ys % n, xs % n)], -g.T if False else -g)
    h = K['furrow'] * furrow + K['depth'] * pit  # mm: furrows 35 micrometer, pores 55 micrometer deep
    h += 0.01 * (noise2d(n, 40, seed + 1) - 0.5)
    return h.astype(np.float32), px_mm


def height_to_normal(h_mm, mm_per_px, strength=1.0):
    gy, gx = np.gradient(h_mm)
    nx = -gx / mm_per_px * strength
    ny = gy / mm_per_px * strength  # image rows go down, +Y of the normal map goes up
    nz = np.ones_like(nx)
    ln = np.sqrt(nx * nx + ny * ny + nz * nz)
    return np.stack([nx / ln, ny / ln, nz / ln], -1)


def save_rgb(path, arr01):
    Image.fromarray((np.clip(arr01, 0, 1) * 255 + 0.5).astype(np.uint8)).save(path)


def lin2srgb(x):
    x = np.clip(x, 0, 1)
    return np.where(x <= 0.0031308, 12.92 * x, 1.055 * np.power(x, 1 / 2.4) - 0.055)


def main():
    argv = sys.argv[1:]
    npz, data_dir, out = argv[0], argv[1], argv[2]
    n = int(argv[argv.index("--size") + 1]) if "--size" in argv else 4096
    os.makedirs(out, exist_ok=True)
    d = np.load(npz)
    V, tris, tuv, tbase, qorig = d["verts"], d["tris"], d["tri_uv"], d["tri_base"], d["quad_orig"]
    jp = dict(zip([str(k) for k in d["joint_names"]], d["joint_pos"]))
    vn = vertex_normals(V, tris)
    log("rasterizing", len(tris), "triangles at", n)
    attrs = np.concatenate([V, vn], 1).astype(np.float32)
    img, tid = rasterize(tris, tuv, attrs, n)
    valid = tid >= 0
    # dilate into empty texels so mips and filtering do not bleed black
    idx = ndi.distance_transform_edt(~valid, return_distances=False, return_indices=True)
    pad = ~valid
    img_full = img[idx[0], idx[1]]
    dist_edge = ndi.distance_transform_edt(~valid)
    P = img_full[..., :3]
    N = img_full[..., 3:]
    N /= np.linalg.norm(N, axis=2, keepdims=True) + 1e-9
    x, y, z = P[..., 0], P[..., 1], P[..., 2]
    # ---- texel size in mm from triangle areas
    tri_area_world = 0.5 * np.linalg.norm(np.cross(V[tris[:, 1]] - V[tris[:, 0]], V[tris[:, 2]] - V[tris[:, 0]]), axis=1)
    tri_area_px = 0.5 * np.abs(((tuv[:, 1, 0] - tuv[:, 0, 0]) * (tuv[:, 2, 1] - tuv[:, 0, 1]) -
                                (tuv[:, 2, 0] - tuv[:, 0, 0]) * (tuv[:, 1, 1] - tuv[:, 0, 1]))) * n * n
    ok = tri_area_px > 1e-6
    # face triangles only (front of the head): median is robust
    front = V[tris].mean(1)[:, 2] > 0.05
    mm_px = float(np.sqrt(np.median(tri_area_world[ok & front] / tri_area_px[ok & front]))) * 1000.0
    log("mm per texel (face median) =", round(mm_px, 4))

    eL, eR = np.array(jp["joint-l-eye"]), np.array(jp["joint-r-eye"])
    ey, ez = (eL[1] + eR[1]) / 2, (eL[2] + eR[2]) / 2
    ex = abs(eL[0])
    # mouth line: front-most surface at x=0 near the upper teeth height
    up_y = jp["helper-upper-teeth"][1]
    col = valid & (np.abs(x) < 0.002) & (np.abs(y - (up_y - 0.0155)) < 0.0012)
    my = up_y - 0.0155  # mouth line measured on the mesh (lips_solid centre 0.7177); +0.011 was 2.6 cm too high
    nose_tip = P[valid][np.argmax(z[valid])]
    log("eye y", round(ey, 4), "mouth y", round(my, 4), "nose tip", nose_tip.round(4))

    geo = "--geo" in argv   # Blender-base head: regions from geometry (no MakeHuman vertex groups)
    if geo:
        facez = z > ez - 0.045
        _ax = np.abs(x) / 0.034                                # lens: both ends taper into the mouth corners, thinner upper lip
        _cl = np.clip(1 - _ax ** 2, 0, 1) ** 0.7
        _yc = my - 0.0004 - 0.0018 * _ax ** 2
        lips = (_ax < 1) & ((y - _yc) < 0.0064 * _cl) & ((_yc - y) < 0.0100 * _cl) & facez
        lids = ((((np.abs(x) - ex) / 0.027) ** 2 + ((y - ey) / 0.0125) ** 2) < 1.0) & facez
        hl = ey + 0.082 + 0.016 * smooth(0.012, 0.05, np.abs(x)) * (1 - smooth(0.052, 0.078, np.abs(x))) - 0.046 * smooth(0.064, 0.088, np.abs(x))   # as hair.py
        scalp = ((y > hl - 0.010) | ((z < ez - 0.025) & (y > ey - 0.07))) & (z < ez + 0.10)
    else:
        base_pix = np.where(valid, tbase[np.maximum(tid, 0)], 0)
        reg = regions_from_json(data_dir, ["lips_solid", "eyelids_solid", "scalp_solid"], qorig, base_pix)
        lips = np.where(valid, reg["lips_solid"], reg["lips_solid"][idx[0], idx[1]])
        lids = np.where(valid, reg["eyelids_solid"], reg["eyelids_solid"][idx[0], idx[1]])
        scalp = np.where(valid, reg["scalp_solid"], reg["scalp_solid"][idx[0], idx[1]])
    lips_f = ndi.gaussian_filter(lips.astype(np.float32), 2.5 / mm_px * 1.1)  # ~2.2 mm feather: soft colour transition into the skin
    lids_f = ndi.gaussian_filter(lids.astype(np.float32), 3)
    if geo and "--v22" in argv:
        # v22 (opt-in): the hard z edge of the scalp mask (z < ez - 0.025 down to the cheek) left a vertical line of grey-tinted scalp skin about 2 cm in front of the ear
        # (the pale smear at the temple); the same mask as soft ramps of 3-4 cm.
        scalp_f = ndi.gaussian_filter(np.clip(np.maximum(smooth(hl - 0.018, hl - 0.002, y), smooth(ez - 0.005, ez - 0.045, z) * smooth(ey - 0.080, ey - 0.060, y)) * smooth(ez + 0.105, ez + 0.095, z), 0, 1).astype(np.float32), 8)
    else:
        scalp_f = ndi.gaussian_filter(scalp.astype(np.float32), 8)
    facefront = smooth(ez - 0.045, ez - 0.005, z)  # 1 on the front of the head
    rng = np.random.default_rng(11)

    # ---------------- macro wrinkle height (mm) ----------------
    H = np.zeros((n, n), np.float32)
    nz1 = lambda cell, seed, o=1: noise2d(n, cell / mm_px, seed, o)  # cell in mm
    nxs = noise2d(n, 1, 0)  # placeholder to keep shape logic simple

    # forehead lines
    fh_win = smooth(0.072, 0.052, np.abs(x)) * smooth(ey + 0.022, ey + 0.034, y) * smooth(ey + 0.092, ey + 0.080, y) * facefront
    for k in range(6):
        yk = ey + 0.036 + 0.0105 * k + 0.0032 * (1 - (x / 0.07) ** 2) + 0.0042 * (nz1(26, 100 + k) - 0.5) * 2 + 0.0028 * (nz1(8, 120 + k) - 0.5) * 2
        amp = np.clip((nz1(16, 200 + k) - 0.30) * 2.6, 0, 1)
        H += fh_win * amp * (1.0 - 0.09 * k) * groove(np.abs(y - yk), 0.0012 + 0.0002 * k, 0.55 * (0.60 + 0.35 * nz1(14, 320 + k)) * (0.85 + 0.2 * (nz1(40, 300 + k) - 0.5)))
    # fine secondary forehead creases between the main lines
    for k in range(7):
        yk = ey + 0.041 + 0.0105 * k + 0.0030 * (1 - (x / 0.07) ** 2) + 0.0050 * (nz1(20, 150 + k) - 0.5) * 2
        amp = np.clip((nz1(9, 250 + k) - 0.45) * 3.0, 0, 1)
        H += fh_win * 0.38 * amp * groove(np.abs(y - yk), 0.00050, 0.8)
    # glabella: two vertical lines + a short horizontal one at the nose root
    gl_win = smooth(ey + 0.006, ey + 0.012, y) * smooth(ey + 0.030, ey + 0.022, y) * facefront
    for s in (-1, 1):
        H += gl_win * groove(np.abs(x - s * 0.0058 - 0.0016 * (nz1(8, 400 + s) - 0.5)), 0.0016, 0.36) * np.clip(nz1(7, 420 + s) * 1.8 - 0.1, 0.3, 1)
    # crow's feet (rays from the outer eye corners) + lower lid creases
    for s, e in ((1, eL), (-1, eR)):
        cx, cy = e[0] + s * 0.0158, e[1] - 0.001
        for a_deg, ln in ((-42, 0.014), (-25, 0.020), (-8, 0.024), (10, 0.022), (28, 0.017), (44, 0.012)):
            a = np.radians(a_deg + 4 * (rng.random() - 0.5))
            ex2, ey2 = cx + s * ln * np.cos(a), cy + ln * np.sin(a)
            dd, t = seg_dist(x, y, cx, cy, ex2, ey2)
            H += facefront * (1 - smooth(0.2, 1.0, t)) * groove(dd, 0.00075, 0.7) * np.clip(nz1(10, 500 + int(a_deg) + 7 * s) * 1.8, 0, 1)
        rr = np.hypot(x - e[0], y - e[1])
        below = smooth(e[1] - 0.004, e[1] - 0.010, y) * smooth(0.022, 0.012, np.abs(x - e[0]))
        for k in range(3):
            rk = 0.0165 + 0.0042 * k
            H += facefront * below * groove(np.abs(rr - rk), 0.0008, 0.6) * np.clip(nz1(14, 600 + k + 3 * s) * 2.0 - 0.15, 0, 1)
    # marionette lines and a secondary nasolabial line
    for s in (-1, 1):
        pts = [(s * 0.027, my - 0.001), (s * 0.030, my - 0.012), (s * 0.028, my - 0.026), (s * 0.024, my - 0.036)]
        dd = poly_dist(x, y, pts)
        H += facefront * smooth(0.0, 0.01, 0.045 - np.abs(x)) * groove(dd, 0.0013, 1.0)
        pts = [(s * 0.017, my + 0.020), (s * 0.026, my + 0.010), (s * 0.032, my - 0.001)]
        H += facefront * groove(poly_dist(x, y, pts), 0.0012, 0.8)
    # vertical lip lines (smoker/age lines) around the mouth
    lip_win = smooth(0.030, 0.022, np.abs(x)) * (smooth(my - 0.022, my - 0.004, y) * smooth(my + 0.022, my + 0.004, y))
    lip_win *= 1 - 0.8 * smooth(0.0035, 0.0, np.abs(y - my))
    lip_crease = np.zeros_like(H)   # same lines as a colour map: the creases are slightly darker and redder
    for i in range(34):
        xi = rng.uniform(-0.027, 0.027)
        wob = 0.0012 * (nz1(8, 700 + i) - 0.5) * 2
        ln_ = facefront * lip_win * groove(np.abs(x - xi - wob), 0.0003, 0.5) * np.clip(nz1(6, 800 + i) * 2 - 0.2, 0, 1)
        H += ln_
        lip_crease = np.maximum(lip_crease, -ln_)
    # the seam between the lips (a real lip line instead of a flat bar) with slightly sagging corners
    seam_y = my + 0.0006 - 0.0016 * (np.abs(x) / 0.024) ** 2 + 0.0004 * (nz1(10, 990) - 0.5) * 2
    H += facefront * smooth(0.028, 0.020, np.abs(x)) * groove(np.abs(y - seam_y), 0.00055, 1.4)
    # primary nasolabial fold as a groove too (the geometry carries the shape, this adds the darker crease at its bottom)
    for s_ in (-1, 1):
        pts = [(s_ * 0.019, my + 0.030), (s_ * 0.027, my + 0.016), (s_ * 0.033, my + 0.002), (s_ * 0.034, my - 0.014)]
        H += facefront * 2.2 * groove(poly_dist(x, y, pts), 0.0018, 0.9) * (0.7 + 0.3 * nz1(14, 970 + s_))
    H *= float(argv[argv.index("--macro") + 1]) if "--macro" in argv else 1.0   # the geometry of the Blender-base head already carries the folds
    # neck folds (horizontal creases of loose skin under the chin); added after the macro scaling because the neck geometry carries no folds
    neck_win = smooth(0.0, 0.2, N[..., 2]) * smooth(0.656, 0.648, y) * smooth(0.585, 0.600, y) * smooth(0.07, 0.05, np.abs(x))
    for k in range(5):
        yk = 0.643 - 0.0105 * k + 0.0035 * (x / 0.05) ** 2 + 0.002 * (nz1(30, 900 + k) - 0.5) * 2
        H += neck_win * groove(np.abs(y - yk), 0.0016, 1.3) * np.clip(nz1(25, 910 + k) * 2.0 - 0.1, 0, 1)
    neck_f = smooth(0.662, 0.50, y) * smooth(0.14, 0.05, np.abs(x))   # all around the neck (the earlier z factor had the wrong sign and left a light band at the front)  # neck region for the colour
    # general crepey fine wrinkles (aged skin): anisotropic noise that is weak on the scalp and lips
    _cr = rng.standard_normal((n, n)).astype(np.float32)   # isotropic: the old (0.5, 0.25) mm filter gave a vertical brushed grain on cheeks and forehead
    crepe = ndi.gaussian_filter(_cr, 0.28 / mm_px) + 0.7 * ndi.gaussian_filter(_cr, 0.6 / mm_px) * 2.0
    H += 0.034 * crepe / (crepe.std() + 1e-6) * (1 - 0.35 * scalp_f) * (1 - 0.7 * lips_f)
    # orange-peel relief (about 0.8 to 1.6 mm cells): breaks up smooth cheeks and the nose
    def nz_xy(cell_x_mm, cell_y_mm, seed):
        # value noise in the 3D face frame (x lateral, y up), so the grain can be stretched along the face, not along UV axes
        g = np.random.default_rng(seed).random((512, 512)).astype(np.float32)
        g = ndi.gaussian_filter(g, 1.0, mode="wrap")
        cx, cy = cell_x_mm / 1000.0, cell_y_mm / 1000.0
        u_ = ((x / cx) % 500).astype(np.float32)
        v_ = ((y / cy) % 500).astype(np.float32)
        z_ = ndi.map_coordinates(g, [v_.ravel(), u_.ravel()], order=1, mode="wrap").reshape(x.shape).astype(np.float32)
        del u_, v_
        return ((z_ - z_.mean()) / (z_.std() + 1e-6)).astype(np.float32)
    peel_fine = nz_xy(0.55, 0.55, 97)      # lids and temples: very fine
    peel_nose = nz_xy(1.7, 1.5, 98)        # nose and cheeks near it: coarse, pitted
    peel_fore = nz_xy(4.5, 1.0, 99)        # forehead: stretched sideways between the creases
    peel_cheek = nz_xy(1.1, 1.1, 96)       # cheeks: medium, round
    w_fore = smooth(ey + 0.03, ey + 0.05, y) * facefront
    w_nose = np.clip(smooth(0.03, 0.012, np.abs(x)) * smooth(ey + 0.01, ey - 0.02, y) * smooth(my, my + 0.02, y), 0, 1)
    w_fine = np.clip(lids_f * 1.5 + smooth(0.03, 0.012, np.minimum(np.hypot(x - eL[0], y - eL[1]), np.hypot(x - eR[0], y - eR[1]))), 0, 1)
    w_cheek = np.clip(1 - w_fore - w_nose - w_fine, 0, 1)
    wsum = w_fore + w_nose + w_fine + w_cheek + 1e-6
    peel = (w_fore * peel_fore + w_nose * peel_nose + w_fine * peel_fine + w_cheek * peel_cheek) / np.sqrt(wsum)
    H += 0.042 * peel * (1 - 0.3 * scalp_f) * (1 - 0.85 * lips_f)
    del peel, peel_fine, peel_nose, peel_fore, peel_cheek, w_fore, w_nose, w_fine, w_cheek, wsum
    import gc; gc.collect()
    # weathered leather network: short crossing fine creases on cheeks, temples and under the eyes
    cheek_z = smooth(0.035, 0.015, np.abs(np.abs(x) - 0.045)) * smooth(ey - 0.065, ey - 0.02, y) * smooth(my + 0.01, my + 0.03, y)
    zone = np.clip(cheek_z * 0.25 + smooth(0.052, 0.07, np.abs(x)) * smooth(ey - 0.03, ey + 0.0, y) * smooth(ey + 0.05, ey + 0.03, y) * facefront +
                   0.7 * np.maximum(smooth(0.03, 0.015, np.hypot(x - ex, y - (ey - 0.02))), smooth(0.03, 0.015, np.hypot(x + ex, y - (ey - 0.02)))), 0, 1) * (1 - lips_f)
    for si, cell in enumerate((2.8, 4.5)):
        rg = 1 - np.abs(2 * noise2d(n, cell / mm_px, 91 + si, 2) - 1)
        net = smooth(0.90, 0.985, rg)
        H += -0.045 * net * zone * (0.5 + 0.5 * noise2d(n, 9 / mm_px, 95 + si))
    log("macro height done")

    # ---------------- colour ----------------
    lf1 = noise2d(n, 18 / mm_px, 21, 3)
    lf2 = noise2d(n, 60 / mm_px, 22, 2)
    blotch = (lf1 - 0.5) * 2
    base = np.array([0.50, 0.325, 0.245], np.float32)[None, None, :] * np.ones((n, n, 1), np.float32)
    mel = 1 + 0.19 * blotch + 0.12 * (lf2 - 0.5) * 2
    alb = base * mel[..., None]
    # haemoglobin: cheeks, nose, ears, bald scalp; weaker forehead
    cheek = smooth(0.035, 0.015, np.abs(np.abs(x) - 0.045)) * smooth(ey - 0.065, ey - 0.02, y) * smooth(my + 0.01, my + 0.03, y)
    nose = smooth(0.026, 0.012, np.hypot(x, (y - (ey - 0.025)) * 0.5)) * smooth(ez + 0.005, ez + 0.03, z)
    # v22: the ear window sat 4-5 cm too far forward (MakeHuman head) and had no upper edge, so on the Blender-base head it covered the temple and cheek in
    # front of the ear (and the whole side of the skull above it): the ear recess below drew a pale, ear-shaped ghost with a vertical edge there. Measured on the
    # Blender-base head: ear z from ez-0.126 to ez-0.069, y from ey-0.069 to ey+0.011.
    if geo and "--v22" in argv:   # opt-in: without it texgen reproduces assets_v21c pixel-exactly
        ear = smooth(0.079, 0.085, np.abs(x)) * smooth(ez - 0.132, ez - 0.120, z) * smooth(ez - 0.068, ez - 0.078, z) * smooth(ey - 0.075, ey - 0.062, y) * smooth(ey + 0.018, ey + 0.006, y)   # |x| from 0.079: the skull side in front of the ear is at 0.075-0.079
    else:
        ear = smooth(0.072, 0.082, np.abs(x)) * smooth(ez - 0.09, ez - 0.07, z) * smooth(ez - 0.02, ez - 0.04, z) * smooth(ey - 0.05, ey - 0.03, y)
    top_f = smooth(ey + 0.035, ey + 0.075, y) * facefront   # high forehead, temples and the scalp above
    red = 0.32 * cheek + 0.26 * nose + 0.38 * ear + 0.05 * scalp_f + 0.06 + 0.30 * blotch.clip(0, 1) * (0.4 + cheek + nose)
    red = red * (1 - 0.65 * np.maximum(top_f, scalp_f))
    alb[..., 0] *= 1 + 0.06 * red
    alb[..., 1] *= 1 - 0.19 * red
    alb[..., 2] *= 1 - 0.14 * red
    # ear relief in the colour: recessed parts (concha, behind the rim) are darker and browner, the rim a little lighter
    ew = (ear > 0.5).astype(np.float32)
    xe = np.abs(np.nan_to_num(x)) * ew
    sig = 5.0 / mm_px
    xb = ndi.gaussian_filter(xe, sig) / (ndi.gaussian_filter(ew, sig) + 1e-6)
    recess = np.clip((xb - np.abs(np.nan_to_num(x))) * 70.0, -0.4, 1.0) * ew
    alb *= 1 - recess[..., None] * np.array([0.30, 0.42, 0.48], np.float32) * (recess[..., None] > 0)
    alb *= 1 + 0.10 * (-recess[..., None]) * (recess[..., None] < 0)
    alb *= 1 - scalp_f[..., None] * np.array([0.08, 0.13, 0.12], np.float32)  # the scalp under white hair is greyer and darker, so it does not glow pink through the hair
    alb *= 1 - neck_f[..., None] * np.array([0.0, 0.07, 0.16], np.float32) * (0.6 + 0.8 * lf2[..., None])  # sallow, sun-weathered neck
    # dark circles / bluish veins under the eyes and at the temples
    for e in (eL, eR):
        under = smooth(0.022, 0.008, np.hypot((x - e[0]) * 0.8, (y - (e[1] - 0.010)) * 1.3)) * smooth(e[1] + 0.002, e[1] - 0.006, y) * facefront
        alb *= (1 - under[..., None] * np.array([0.14, 0.12, 0.04]))
    # eyelids: slightly redder, thinner
    lid_n = noise2d(n, 2.5 / mm_px, 61, 3)
    lid_m = noise2d(n, 9 / mm_px, 62, 2)
    alb[..., 0] *= 1 + (0.02 + 0.10 * (lid_n - 0.5)) * lids_f
    alb[..., 1] *= 1 - (0.03 + 0.13 * (lid_m - 0.35)) * lids_f
    alb[..., 2] *= 1 + 0.10 * (lid_m - 0.5) * lids_f  # bluish-brown patches: periorbital pigmentation
    alb *= (1 - 0.10 * np.clip(lid_m - 0.45, 0, 1)[..., None] * lids_f[..., None])
    # fine blood-vessel network around the eyes (thin skin)
    ves = smooth(0.90, 0.975, 1 - np.abs(ndi.gaussian_filter(np.random.default_rng(63).standard_normal((n, n)).astype(np.float32), 3 / mm_px) * 60))
    near_eye = np.maximum(lids_f, smooth(0.030, 0.012, np.minimum(np.hypot(x - eL[0], y - eL[1]), np.hypot(x - eR[0], y - eR[1]))))
    alb[..., 1] *= 1 - 0.16 * ves * near_eye
    alb[..., 2] *= 1 - 0.08 * ves * near_eye
    # lips
    lipc = np.array([0.40, 0.23, 0.19], np.float32)
    lip_var = 0.9 + 0.2 * noise2d(n, 5 / mm_px, 31)
    lip_var = lip_var * (0.92 + 0.16 * noise2d(n, 1.6 / mm_px, 33, 2))
    lip_w = lips_f * np.clip(0.50 + 0.30 * noise2d(n, 3.5 / mm_px, 34, 2) + 0.20 * np.exp(-(x / 0.012) ** 2) - 0.25 * smooth(0.020, 0.032, np.abs(x)), 0.2, 0.9)   # redder in the middle, paler and less uniform towards the corners
    alb = alb * (1 - lip_w[..., None]) + lipc * lip_var[..., None] * lip_w[..., None]
    lc_ = np.clip(lip_crease / (lip_crease.max() + 1e-9), 0, 1) * (1 - 0.5 * smooth(0.0035, 0.0, np.abs(y - my)))
    alb *= 1 - 0.34 * lc_[..., None] * np.array([0.35, 0.8, 0.75], np.float32)
    del lip_crease, lc_
    seam_c = smooth(0.0016, 0.0, np.abs(y - (my + 0.0006 - 0.0016 * (np.abs(x) / 0.024) ** 2))) * smooth(0.028, 0.02, np.abs(x)) * facefront
    alb *= (1 - 0.45 * seam_c[..., None] * np.array([0.5, 0.8, 0.8], np.float32))
    border = np.clip(ndi.gaussian_filter(lips_f, 1.2 / mm_px) - lips_f, 0, 1)  # paler vermilion border just outside the lips
    alb = alb * (1 - 0.7 * border[..., None] * np.array([0.0, 0.05, 0.12], np.float32)) + 0.02 * border[..., None]
    # age spots (two size classes) weighted by region
    w_spot = (0.35 + 1.0 * cheek + 1.1 * smooth(ey + 0.03, ey + 0.07, y) + 1.8 * scalp_f + 1.2 * top_f + 0.5 * smooth(0.06, 0.075, np.abs(x)) + 1.2 * neck_f) * (1 - lips_f) * (1 - lids_f)
    spots = np.zeros((n, n), np.float32)
    for size_mm, count, depth in ((3.0, 560, 0.30), (7.5, 170, 0.24)):
        imp = np.zeros((n, n), np.float32)
        cand = np.argwhere(valid)
        probs = w_spot[valid]
        probs = probs / probs.sum()
        pick = cand[rng.choice(len(cand), count, p=probs)]
        imp[pick[:, 0], pick[:, 1]] = rng.uniform(0.5, 1.0, count)
        b = ndi.gaussian_filter(imp, size_mm / mm_px * 0.45)
        b = b / (b.max() + 1e-9)
        edge = noise2d(n, 1.4 / mm_px, 41 + int(size_mm), 2)
        sp = smooth(0.18, 0.30, b * 1.4 + 0.12 * (edge - 0.5))
        spots = np.maximum(spots, sp * depth)
    alb *= (1 - spots[..., None] * np.array([0.30, 0.55, 0.75], np.float32))
    # broken capillaries on nose and cheeks: thin ridged-noise lines
    rid = 1 - np.abs(2 * noise2d(n, 5 / mm_px, 51, 3) - 1)
    cap = smooth(0.925, 0.982, rid) * (0.9 * nose + 0.8 * cheek * smooth(ey + 0.004, ey - 0.014, y))   # not on the forehead
    # (applied only to the Cycles reference copy at the end: the engine adds capillaries and veins with SkinMaterial's vein layer)
    # mid-scale mottling (1-3 cm): sun damage, uneven redness; sallow yellow-grey overall
    lf3 = noise2d(n, 9 / mm_px, 24, 3)
    alb[..., 0] *= 1 + 0.07 * (lf3 - 0.5) * 2
    alb[..., 1] *= 1 + 0.05 * (noise2d(n, 11 / mm_px, 25, 2) - 0.5) * 2
    alb *= np.array([1.0, 1.0, 0.98], np.float32)
    # bluish-green veins at the temples and under the eyes
    temple = smooth(0.045, 0.058, np.abs(x)) * smooth(ey - 0.02, ey + 0.0, y) * smooth(ey + 0.06, ey + 0.04, y) * smooth(ez + 0.01, ez - 0.02, z)
    temple = np.maximum(temple, 0.5 * smooth(0.022, 0.012, np.hypot(np.abs(x) - 0.03, y - (ey - 0.022))) * facefront)
    vein_r = 1 - np.abs(2 * noise2d(n, 14 / mm_px, 81, 2) - 1)
    # veins lie below the skin: wide and blurred (a soft bluish-green shade), not painted lines
    veins = np.clip(ndi.gaussian_filter(smooth(0.90, 0.985, vein_r), 1.7 / mm_px) * 1.5, 0, 1) * temple
    del vein_r
    vein_map = np.stack([veins, cap, np.zeros_like(veins)], -1).astype(np.float16)
    # white / grey stubble: bluish-grey underlay + light specks (the strands themselves are hair cards in the engine)
    beard = smooth(ey - 0.045, ey - 0.06, y) * smooth(0.082, 0.07, np.abs(x)) * facefront * (1 - lips_f) * (1 - lids_f) * smooth(my + 0.032, my + 0.018, y) \
        + facefront * smooth(my + 0.012, my + 0.002, y) * smooth(0.032, 0.024, np.abs(x)) * smooth(my + 0.016, my + 0.010, y) * (1 - lips_f)
    beard = beard * (1 - smooth(0.036, 0.022, np.abs(x)) * smooth(my + 0.008, my + 0.018, y))  # no stubble tint beside the nostrils
    beard = np.clip(beard, 0, 1) * (0.55 + 0.45 * noise2d(n, 12 / mm_px, 61, 2)) * smooth(0.0, 0.015, ez - 0.0 + z - 0.0 + 0.0) * smooth(0.628, 0.652, y)   # the y factor ends the tint at the chin: the z-based facefront mask drew an arc across the neck
    spk = np.zeros((n, n), np.float32)
    dens = beard.mean() + 1e-6
    cnt = int(60 * (n * mm_px / 1000 * 6.0) ** 2 * 0.0 + 0.0)
    ys_, xs_ = np.nonzero(beard > 0.15)
    sel = rng.choice(len(ys_), size=min(len(ys_) // 28, 900000), replace=False) if len(ys_) else []
    spk[ys_[sel], xs_[sel]] = rng.uniform(0.4, 1.0, len(sel))
    spk = ndi.gaussian_filter(spk, 0.5)
    spk = np.clip(spk * 3.2, 0, 1) * beard
    alb = alb * (1 - 0.11 * beard[..., None] * np.array([0.95, 1.0, 0.85], np.float32))
    alb = alb * (1 - 0.65 * spk[..., None]) + np.array([0.50, 0.49, 0.47], np.float32) * 0.65 * spk[..., None]
    alb = np.clip(alb, 0, 1)
    save_rgb(os.path.join(out, "skin_veins.png"), vein_map)
    del vein_map, veins, cap
    import gc; gc.collect()
    log("colour done")

    # ---------------- normal / roughness / ao ----------------
    cav = ndi.gaussian_filter(H, 2.5 / mm_px) - H  # positive in grooves
    ao = 1 - np.clip(cav * 1.8, 0, 0.8)
    rough = np.full((n, n), 0.60, np.float32)
    oily = smooth(0.04, 0.0, np.abs(x)) * smooth(ey - 0.03, ey + 0.0, y) * smooth(my + 0.0, ey - 0.03, y) * 0 + \
        smooth(0.028, 0.012, np.abs(x)) * smooth(ey + 0.09, ey + 0.05, y) * smooth(ey + 0.01, ey + 0.04, y)  # forehead centre
    oily += nose * 0.9 + cheek * 0.25
    rough -= 0.06 * np.clip(oily, 0, 1)   # was 0.12: forehead and nose read as wet plastic
    rough += 0.09 * smooth(ey + 0.025, ey + 0.06, y) * facefront * (1 - lips_f)   # forehead and temples: no blown-out highlights
    rough += 0.10 * beard + 0.06 * smooth(0.05, 0.1, ey + 0.03 - y) * (1 - lips_f)
    rough = rough - 0.09 * np.maximum(top_f, scalp_f) * (1 - beard)   # fine shine on the bald top
    rough = rough * (1 - lips_f) + 0.58 * lips_f
    rough += 0.10 * smooth(0.1, 0.5, -H) + 0.26 * (noise2d(n, 6 / mm_px, 71, 3) - 0.5) + 0.10 * smooth(0.012, 0.0, np.minimum(np.abs(y - (ey - 0.020)), 0.05)) * facefront + 0.06 * (noise2d(n, 1.2 / mm_px, 72, 2) - 0.5)
    rough = np.clip(rough, 0.2, 0.8)
    nrm = height_to_normal(H, mm_px, 1.0)
    log("maps done")

    save_rgb(os.path.join(out, "skin_albedo.png"), lin2srgb(alb))
    del alb; gc.collect()
    # lids get LESS scattering: their thin skin next to the eyeball otherwise glows orange-red into the eye (checked with sss off / eye hidden)
    sss = np.clip(0.5 + 0.25 * ear + 0.10 * nose + 0.35 * lips_f - 0.1 * scalp_f, 0.3, 1.0) * (1 - 0.7 * np.clip(lids_f * 1.3 + smooth(0.014, 0.006, np.minimum(np.hypot(x - eL[0], y - eL[1]), np.hypot(x - eR[0], y - eR[1]))), 0, 1))
    Image.fromarray((sss * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, "skin_sss.png"))
    save_rgb(os.path.join(out, "skin_normal.png"), nrm * 0.5 + 0.5)
    del nrm; gc.collect()
    Image.fromarray((np.clip(rough, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, "skin_roughness.png"))
    Image.fromarray((np.clip(ao, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, "skin_ao.png"))
    # pore strength mask (0 on lips and scalp, strongest on nose/cheeks), wrinkle-height preview
    pore = (0.45 + 0.35 * noise2d(n, 7 / mm_px, 75, 3) + 0.2 * np.clip(nose + cheek * 0.7 + oily * 0.5, 0, 1)) * (1 - lips_f * 0.9) * (1 - 0.3 * scalp_f) * (1 - 0.5 * lids_f)
    Image.fromarray((np.clip(pore, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, "skin_pore_mask.png"))
    for kind, suffix, sd in (("cheek", "", 3), ("nose", "_nose", 5), ("fore", "_fore", 7)):
        hh, pmm = detail_tile(1024, 8.0, sd, kind)
        dn = height_to_normal(hh, pmm, 1.0)
        save_rgb(os.path.join(out, "skin_detail_normal%s.png" % suffix), dn * 0.5 + 0.5)
        # the same tile as a height image (0.5 = flat, +-0.12 mm full range), used by the Cycles reference render
        Image.fromarray((np.clip(hh / 0.24 + 0.5, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, "skin_detail_height%s.png" % suffix))
    # region weights for the three tiles: R = nose, G = forehead, B = everything else (cheeks, chin, temples)
    r_fore = smooth(ey + 0.03, ey + 0.05, y) * facefront
    r_nose = np.clip(smooth(0.03, 0.012, np.abs(x)) * smooth(ey + 0.01, ey - 0.02, y) * smooth(my, my + 0.02, y), 0, 1)
    r_cheek = np.clip(1 - r_fore - r_nose, 0, 1)
    reg = np.stack([r_nose, r_fore, r_cheek], -1)
    reg = reg / np.maximum(reg.sum(-1, keepdims=True), 1e-6)
    save_rgb(os.path.join(out, "skin_region.png"), np.asarray(Image.fromarray((reg * 255 + 0.5).astype(np.uint8)).resize((2048, 2048), Image.BILINEAR)).astype(np.float32) / 255)
    json.dump({"texels_mm": mm_px, "size": n, "detail_tile_mm": 8.0,
               "detail_scale": float(n * mm_px / 8.0),
               "eye_y": float(ey), "mouth_y": float(my)}, open(os.path.join(out, "skin_info.json"), "w"), indent=1)
    log("written to", out)


if __name__ == "__main__":
    main()
