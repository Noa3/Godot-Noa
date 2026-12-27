"""Second, non-overlapping UV layout for the head (for the sweat simulation) and the masks that live in it.

UV2 is a cylindrical projection around the vertical axis of the head: u = azimuth (face centred at u = 0.5, seam at the back of the
neck), v = height. Every skin point has one place except where the surface folds back over itself along a ray from the axis
(ear flaps, under the nose and chin); the sweat thread knows this. Texel density on the face at 4096 px: about 0.15 mm (u) x 0.11 mm (v).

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


def make_masks(co_b, uv2, uv1_vertex, hair_pts, ao_img, eye_z, mouth_z, out_dir, size=SIZE):
    """co_b vertices (Blender frame), uv2 per vertex, uv1_vertex per vertex (atlas UV of the albedo, to read the AO),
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
    img, dist, have = _splat(uv2, fr, size)
    img = _smooth(img, 1.0)
    img[dist > 3.0] = 0.0
    Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8), "L").save(out_dir + "/sweat_friction.png")
    # sweat rate by region (Blender frame: z up, face to -y)
    x, y, z = co_b[:, 0], co_b[:, 1], co_b[:, 2]
    front = y < (y.min() + 0.10)
    sm = lambda a, b, t: np.clip((t - a) / (b - a), 0, 1) ** 2 * (3 - 2 * np.clip((t - a) / (b - a), 0, 1))
    rate = np.full(len(co_b), 0.25, np.float32)
    rate = np.where(front & (z > eye_z - 0.03), np.maximum(rate, 0.55), rate)                        # cheeks and temples
    rate = np.maximum(rate, (front * sm(eye_z + 0.012, eye_z + 0.045, z) * 1.0).astype(np.float32))  # forehead
    nose = front * (np.abs(x) < 0.02) * sm(mouth_z + 0.01, mouth_z + 0.025, z) * (1 - sm(eye_z - 0.005, eye_z + 0.01, z))
    rate = np.maximum(rate, (nose * 0.9).astype(np.float32))                                          # nose
    lip = front * (np.abs(x) < 0.03) * (z > mouth_z + 0.004) * (z < mouth_z + 0.020)
    rate = np.maximum(rate, (lip * 0.8).astype(np.float32))                                           # upper lip
    rate = np.where(z < mouth_z - 0.06, np.minimum(rate, 0.3), rate)                                  # neck
    img, dist, have = _splat(uv2, rate, size)
    img = _smooth(img, 4.0)
    img[dist > 3.0] = 0.0
    Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8), "L").save(out_dir + "/sweat_rate.png")
    return {"friction_mean": float(fr.mean()), "rate_mean": float(rate.mean())}
