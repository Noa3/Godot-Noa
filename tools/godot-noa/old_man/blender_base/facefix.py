"""Old-face structure for the aged head (position-only function, applied to every aged mesh like lidfix.py and mouthfix.py).

Python -I facefix.py in.npz out.npz
The base cheeks are one flat plane from the ear to the beard. This adds what an old face has: nasolabial folds with a puffy cheek
above them, a hollow under the cheekbone, a few shallow crow's-feet depressions, marionette grooves and jowls that sag at the jaw.
Everything is a smooth displacement mostly along the face normal direction (-y, forward), so the base mesh keeps its topology. Aged frame: z up, face -y.
"""
import sys
import numpy as np

SEAM_Z = 1.5005
EYE_Z = 1.5737


def bell(t):
    return np.exp(-t * t)


def poly_dist(x, z, pts):
    """distance of (x, z) to the polyline pts, and the parameter along it (0..1 by length)"""
    best = np.full(x.shape, 9.0)
    tpar = np.zeros(x.shape)
    tot = sum(np.hypot(pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1]) for i in range(len(pts) - 1))
    acc = 0.0
    for i in range(len(pts) - 1):
        (x0, z0), (x1, z1) = pts[i], pts[i + 1]
        dx, dz = x1 - x0, z1 - z0
        L2 = dx * dx + dz * dz
        t = np.clip(((x - x0) * dx + (z - z0) * dz) / L2, 0, 1)
        d = np.hypot(x - (x0 + t * dx), z - (z0 + t * dz))
        m = d < best
        best = np.where(m, d, best)
        tpar = np.where(m, (acc + t * np.sqrt(L2)) / tot, tpar)
        acc += np.sqrt(L2)
    return best, tpar


def fix(co, scale=1.0):
    x, y, z = co[:, 0], co[:, 1], co[:, 2]
    out = co.copy()
    ax = np.abs(x)
    s = np.sign(x)
    xw = np.exp(-(ax / 0.072) ** 6)                      # not on the ears and temples
    fw = np.clip((-y - 0.05) / 0.03, 0, 1)               # only skin on the front half of the head
    asym = 1 + 0.08 * np.tanh(x / 0.03)                  # the two sides are not identical
    d = np.zeros_like(x)
    dz = np.zeros_like(x)
    zr = z - SEAM_Z
    # nasolabial fold: from the nose wing down past the mouth corner, deepest in its upper half, fading out towards the jaw
    pts = [(0.019, SEAM_Z + 0.030), (0.027, SEAM_Z + 0.016), (0.033, SEAM_Z + 0.002), (0.034, SEAM_Z - 0.014), (0.032, SEAM_Z - 0.028)]
    dd, t = poly_dist(ax, z, pts)
    fold = -0.0016 * bell(dd / 0.0024) * (1.0 - 0.55 * t) * np.clip(t * 6, 0, 1)
    # puffy cheek just above/outside the fold (the skin rolls over it)
    side = (ax - np.interp(z, [p[1] for p in pts[::-1]], [p[0] for p in pts[::-1]])) / 0.0085
    roll = 0.0014 * bell((side - 1.0)) * smooth_w(zr, 0.004, 0.034)
    d += (fold + roll) * asym
    # hollow below the cheekbone, cheekbone itself slightly proud
    d += -0.0020 * bell((ax - 0.040) / 0.014) * bell((z - (EYE_Z - 0.050)) / 0.011) * asym
    d += 0.0008 * bell((ax - 0.046) / 0.012) * bell((z - (EYE_Z - 0.021)) / 0.008)
    # crow's feet: three faint depressions radiating from the outer eye corner (corner at about x 0.043)
    cx, cz = 0.0455, EYE_Z - 0.002
    for ang, ln in ((-35, 0.016), (-15, 0.021), (8, 0.019)):
        a = np.radians(ang)
        ex_, ez_ = cx + ln * np.cos(a), cz + ln * np.sin(a)
        dd, t = poly_dist(ax, z, [(cx, cz), (ex_, ez_)])
        d += -0.00045 * bell(dd / 0.0011) * (1 - t) * asym
    # marionette groove from the mouth corner down, and the jowl outside it: it hangs and bulges
    dd, t = poly_dist(ax, z, [(0.029, SEAM_Z - 0.012), (0.030, SEAM_Z - 0.030), (0.027, SEAM_Z - 0.048)])
    d += -0.0014 * bell(dd / 0.0030) * (1 - 0.4 * t)
    jx, jz = 0.050, SEAM_Z - 0.042
    d += 0.0026 * bell((ax - jx) / 0.014) * bell((z - jz) / 0.016) * asym
    dz += -0.0016 * bell((ax - jx) / 0.016) * bell((z - jz) / 0.020)      # sags down
    # a little slack under the chin line
    d += 0.0010 * bell(ax / 0.035) * bell((z - (SEAM_Z - 0.066)) / 0.010)
    w = xw * fw * scale
    out[:, 1] -= d * w
    out[:, 2] += dz * w
    return out


def smooth_w(r, a, b):
    """1 between a and b (above the mouth seam), smooth edges"""
    return np.clip((r - a + 0.006) / 0.012, 0, 1) * np.clip((b + 0.008 - r) / 0.016, 0, 1)


if __name__ == "__main__":
    d = dict(np.load(sys.argv[1]))
    co = fix(d["co"].astype(np.float64), float(sys.argv[3]) if len(sys.argv) > 3 else 1.0)
    print("max move mm", np.abs(co - d["co"]).max() * 1000)
    d["co"] = co.astype(d["co"].dtype)
    np.savez(sys.argv[2], **d)
