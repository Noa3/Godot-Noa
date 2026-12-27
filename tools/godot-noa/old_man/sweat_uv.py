"""Second, non-overlapping UV layout for the head (for the sweat simulation) and the masks that live in it.

UV2 (v19) is per face corner: the bulk of the skin is a cylindrical projection around the vertical axis of the head (u = azimuth, face
centred at u = 0.5, v = height, scaled to the lower 77 % of the square, about 0.14 mm/texel), and the places where a cylinder
stretches get their own planar islands in the free strip at the top of the square: the crown (projected from above), the band under
the nose and over the upper lip (projected from below-front) and the two ears (projected along the ear normal). Islands never
overlap and are never mirrored (the simulation writes per texel); margins 6 px.

Masks (8-bit greyscale, 4096 x 4096, in UV2):
  sweat_friction.png  white = drops are held back: strand density (brows, beard, hair), deep wrinkles (AO cavity of the skin textures)
  sweat_rate.png      white = sweats a lot: forehead, nose, upper lip high, cheeks medium, neck low
"""
import numpy as np
from PIL import Image
from scipy.spatial import cKDTree
from scipy import ndimage

SIZE = 4096


def cylinder_uv(co_b):
    """co_b: (n,3) Blender-frame vertices of the head (x lateral, -y forward, z up). Returns (n,2) UV in [0,1]."""
    top = co_b[:, 2] > co_b[:, 2].max() - 0.25
    yc = float(co_b[top, 1].mean())
    az = np.arctan2(co_b[:, 0], -(co_b[:, 1] - yc))            # 0 = straight ahead
    u = az / (2 * np.pi) + 0.5
    zmin, zmax = float(co_b[:, 2].min()), float(co_b[:, 2].max())
    v = (co_b[:, 2] - zmin) / (zmax - zmin)
    return np.stack([u, v], 1)


STRIP = 0.77            # the cylinder occupies v in [0, STRIP]; the islands live above it


def _plane_axes(d):
    d = np.asarray(d, float) / np.linalg.norm(d)
    e1 = np.cross([0, 0, 1.0], d)
    if np.linalg.norm(e1) < 1e-6:
        e1 = np.array([1.0, 0, 0])
    e1 /= np.linalg.norm(e1)
    e2 = np.cross(d, e1)
    return e1, e2


def layout_uv2(co_b, q, size=SIZE, verbose=True):
    """Per-corner UV2 for the quads q (n,4) of the head (vertices co_b, Blender frame, z up, face towards -y).
    Returns (uv (n*4, 2), island (n,) 0 = cylinder, 1 = crown, 2 = under nose / upper lip, 3 = left ear, 4 = right ear, 5 = lips and chin)."""
    nq = len(q)
    P = co_b[q]                                                    # (n,4,3)
    c = P.mean(1)
    nrm = np.cross(P[:, 2] - P[:, 0], P[:, 3] - P[:, 1])
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-12)
    zc = float(c[:, 2].max())
    top = co_b[:, 2] > co_b[:, 2].max() - 0.25
    yc = float(co_b[top, 1].mean())
    # orientation check: outward normals point away from the axis of the head
    out = (c[:, 0] * nrm[:, 0] + (c[:, 1] - yc) * nrm[:, 1])
    if np.median(out[c[:, 2] > 0.75]) < 0:
        nrm = -nrm
    isl = np.zeros(nq, np.int8)
    crown = (nrm[:, 2] > 0.62) & (c[:, 2] > 0.82)
    isl[crown] = 1
    dn = np.array([0.0, -0.5, -0.85]); dn /= np.linalg.norm(dn)
    nose = (np.abs(c[:, 0]) < 0.052) & (c[:, 2] > 0.712) & (c[:, 2] < 0.752) & (c[:, 1] < -0.120) & ((nrm @ dn) > 0.20)   # v20: wider, takes the nose flanks and the nasolabial folds
    isl[nose & ~crown] = 2
    dl = np.array([0.0, -0.93, -0.37]); dl /= np.linalg.norm(dl)
    lipchin = (np.abs(c[:, 0]) < 0.046) & (c[:, 2] > 0.640) & (c[:, 2] <= 0.712) & (c[:, 1] < -0.115) & ((nrm @ dl) > 0.25)   # lips and chin as one island, seen from the front and slightly below
    isl[lipchin & (isl == 0)] = 5
    ear = (np.abs(c[:, 0]) > 0.066) & (np.abs(nrm[:, 0]) > 0.5) & (c[:, 1] > -0.060) & (c[:, 1] < 0.012) & (c[:, 2] > 0.725) & (c[:, 2] < 0.815)
    isl[ear & (isl == 0) & (c[:, 0] > 0)] = 3
    isl[ear & (isl == 0) & (c[:, 0] < 0)] = 4
    # cylinder for everything (island faces are overwritten below)
    uvc = cylinder_uv(co_b)
    uvc[:, 1] *= STRIP
    uv = uvc[q.ravel()].reshape(nq, 4, 2).copy()
    # planar islands, packed left to right in the strip above the cylinder (rows 0 .. (1-STRIP)*size)
    strip_px = (1 - STRIP) * size - 12
    x0 = 6.0
    for k, axis, dens_mm in ((1, (0.0, 0.0, 1.0), 0.21), (2, tuple(dn), 0.11), (5, tuple(dl), 0.12), (3, (1.0, 0.0, 0.0), 0.15), (4, (-1.0, 0.0, 0.0), 0.15)):
        m = isl == k
        if not m.any():
            continue
        e1, e2 = _plane_axes(axis)
        if k == 4:
            e1 = -e1                                           # keep the right ear's picture the same way round as the left ear's
        a = P[m] @ e1
        b = P[m] @ e2
        a0, b0 = a.min(), b.min()
        w_m, h_m = a.max() - a0, b.max() - b0
        px_per_m = 1.0 / (dens_mm / 1000.0)
        px_per_m = min(px_per_m, strip_px / max(h_m, 1e-6))
        a = (a - a0) * px_per_m + x0
        b = (b - b0) * px_per_m + 6.0
        uv[m, :, 0] = a / size
        uv[m, :, 1] = 1.0 - b / size
        if verbose:
            print("uv2 island", k, int(m.sum()), "faces", "%.0f x %.0f px" % (w_m * px_per_m, h_m * px_per_m), "%.3f mm/texel" % (1000 / px_per_m))
        x0 += w_m * px_per_m + 12
    if x0 > size - 6:
        raise RuntimeError("UV2 islands do not fit in the strip: %.0f px" % x0)
    return uv.reshape(-1, 2), isl


def _splat(uv, val, size=SIZE):
    """Splat per-vertex values into an image (mean per texel) and fill the gaps with the nearest value."""
    ix = np.clip((uv[:, 0] * size).astype(int), 0, size - 1)
    iy = np.clip(((1 - uv[:, 1]) * size).astype(int), 0, size - 1)
    acc = np.zeros((size, size), np.float32)
    cnt = np.zeros((size, size), np.float32)
    np.add.at(acc, (iy, ix), val.astype(np.float32))
    np.add.at(cnt, (iy, ix), 1.0)
    have = cnt > 0
    img = np.where(have, acc / np.maximum(cnt, 1), 0.0)
    idx = ndimage.distance_transform_edt(~have, return_distances=False, return_indices=True)
    filled = img[idx[0], idx[1]]
    dist = ndimage.distance_transform_edt(~have)
    return filled, dist, have


def _smooth(a, s):
    return ndimage.gaussian_filter(a, s)


def make_masks(co_b, uv2, loop_vtx, uv1_vertex, hair_pts, ao_img, eye_z, mouth_z, out_dir, size=SIZE):
    """co_b vertices (Blender frame), uv2 per face corner (loop_vtx = vertex index of every corner), uv1_vertex per vertex (atlas UV of the albedo, to read the AO),
    hair_pts (m,3) cross-section midpoints of Hair, Beard and Brows in the same frame, ao_img (h,w) 0..1 or None."""
    # strand density around every vertex (count within 3 mm), normalised so that a dense beard is 1
    tree = cKDTree(hair_pts)
    cnt = np.array([len(x) for x in tree.query_ball_point(co_b, 0.003)], np.float32) if len(co_b) < 200000 else \
        tree.query_ball_point(co_b, 0.003, return_length=True).astype(np.float32)
    dens = np.clip(cnt / max(np.percentile(cnt[cnt > 0], 90), 1.0), 0, 1) if (cnt > 0).any() else cnt
    # wrinkle cavity from the AO texture
    if ao_img is not None:
        h, w = ao_img.shape
        px = np.clip((uv1_vertex[:, 0] * w).astype(int), 0, w - 1)
        py = np.clip(((1 - uv1_vertex[:, 1]) * h).astype(int), 0, h - 1)
        ao = ao_img[py, px]
        cav = np.clip((1.0 - ao) * 3.0, 0, 1)
    else:
        cav = np.zeros(len(co_b), np.float32)
    fr = np.clip(np.maximum(dens, cav * 0.8), 0, 1)
    img, dist, have = _splat(uv2, fr[loop_vtx], size)
    img = _smooth(img, 1.0)
    img[dist > 3.0] = 0.0
    Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8), "L").save(out_dir + "/sweat_friction.png")
    # sweat rate by region (Blender frame: z up, face to -y)
    x, y, z = co_b[:, 0], co_b[:, 1], co_b[:, 2]
    front = y < (y.min() + 0.10)
    sm = lambda a, b, t: np.clip((t - a) / (b - a), 0, 1) ** 2 * (3 - 2 * np.clip((t - a) / (b - a), 0, 1))
    rate = np.full(len(co_b), 0.25, np.float32)
    # v19: a more even pattern. Temples, cheeks and upper lip were 0.19-0.38 and stayed dry; now about 0.5-0.6
    face = (y < (y.min() + 0.17)) & (z > mouth_z - 0.012) & (np.abs(x) < 0.075)
    rate = np.where(face, np.maximum(rate, 0.55), rate)                                              # cheeks and temples
    rate = np.maximum(rate, (front * sm(eye_z + 0.012, eye_z + 0.045, z) * 1.0).astype(np.float32))  # forehead
    nose = front * (np.abs(x) < 0.02) * sm(mouth_z + 0.01, mouth_z + 0.025, z) * (1 - sm(eye_z - 0.005, eye_z + 0.01, z))
    rate = np.maximum(rate, (nose * 0.9).astype(np.float32))                                          # nose
    side = front * sm(0.010, 0.016, np.abs(x)) * (1 - sm(0.026, 0.034, np.abs(x))) * sm(mouth_z + 0.012, mouth_z + 0.024, z) * (1 - sm(eye_z - 0.012, eye_z - 0.002, z))
    rate = np.maximum(rate, (side * 0.95).astype(np.float32))                                         # sides of the nose wings: highest
    lip = front * (np.abs(x) < 0.03) * (z > mouth_z + 0.004) * (z < mouth_z + 0.020)
    rate = np.maximum(rate, (lip * 0.6).astype(np.float32))                                           # upper lip
    hl = front * sm(eye_z + 0.045, eye_z + 0.06, z) * (1 - sm(eye_z + 0.075, eye_z + 0.095, z))
    rate = np.maximum(rate, (hl * 1.0).astype(np.float32))                                            # along the hairline
    rate = np.where(z < mouth_z - 0.06, np.minimum(rate, 0.3), rate)                                  # neck
    img, dist, have = _splat(uv2, rate[loop_vtx], size)
    img = _smooth(img, 4.0)
    img[dist > 3.0] = 0.0
    Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8), "L").save(out_dir + "/sweat_rate.png")
    return {"friction_mean": float(fr.mean()), "rate_mean": float(rate.mean())}
