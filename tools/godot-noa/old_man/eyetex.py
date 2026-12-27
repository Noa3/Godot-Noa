"""Eye textures: iris disc (no pupil; the engine draws the pupil) and a tileable sclera. Our own procedural design:
grey-blue iris with an amber ring around the pupil, radial fibres, collarette, crypts, limbal ring and an arcus senilis
(the pale ring at the cornea edge that is typical for old people). Usage: python eyetex.py <out dir>"""
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage as ndi


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def main(out, n=1024, seed=17):
    os.makedirs(out, exist_ok=True)
    rng = np.random.default_rng(seed)
    # polar noise: axis 0 = angle (periodic), axis 1 = radius
    A, R = 1024, 512
    def pn(sa, sr, s):
        z = ndi.gaussian_filter(np.random.default_rng(s).standard_normal((A, R)).astype(np.float32), (sa, sr), mode=("wrap", "nearest"))
        return (z - z.mean()) / (z.std() + 1e-9)
    fibres = pn(1.6, 14, 1) * 0.6 + pn(0.8, 6, 2) * 0.4          # long radial streaks
    cloud = pn(14, 30, 3)
    crypts = pn(5, 9, 4)
    r = (np.arange(R) + 0.5) / R
    rr = r[None, :]
    inner = np.array([0.34, 0.24, 0.13]); outer = np.array([0.20, 0.25, 0.29])   # old iris: greyed, only a little blue left
    mixr = smooth(0.18, 0.62, rr + 0.06 * cloud)
    col = inner[None, None, :] * (1 - mixr[..., None]) + outer[None, None, :] * mixr[..., None]
    col = col * (1 + 0.55 * fibres[..., None]) * (1 + 0.10 * cloud[..., None])
    coll = np.exp(-((rr - 0.40) / 0.025) ** 2) * (0.6 + 0.4 * pn(3, 3, 5))
    col = col + 0.10 * coll[..., None] * np.array([1.0, 0.8, 0.5])
    pit = smooth(1.1, 1.8, crypts) * smooth(0.3, 0.55, rr) * (1 - smooth(0.8, 0.95, rr))
    col = col * (1 - 0.6 * pit[..., None])
    col = col * (1 - 0.90 * smooth(0.66, 0.98, rr)[..., None])      # broad dark limbal ring with a soft inner edge
    ang = (np.arange(A) + 0.5) / A * 2 * np.pi
    arcus_w = (0.35 + 0.65 * np.abs(np.sin(ang)))[:, None]          # stronger top and bottom
    arcus = smooth(0.74, 0.96, rr) * (1 - 0.6 * smooth(0.97, 1.0, rr)) * arcus_w * (0.6 + 0.4 * (pn(2, 6, 6) * 0.5 + 0.5)) * 0.62
    col = col * (1 - arcus[..., None]) + np.array([0.62, 0.62, 0.60])[None, None, :] * arcus[..., None]
    col = np.clip(col, 0, 1)
    # polar -> cartesian disc, image covers radius 1.0 at half width
    yy, xx = np.mgrid[0:n, 0:n]
    cx = (xx + 0.5) / n * 2 - 1
    cy = 1 - (yy + 0.5) / n * 2
    rad = np.hypot(cx, cy)
    th = (np.arctan2(cy, cx) % (2 * np.pi)) / (2 * np.pi)
    coords = np.stack([th * A - 0.5, rad * R - 0.5])
    disc = np.stack([ndi.map_coordinates(col[..., c], coords, order=1, mode="nearest") for c in range(3)], -1)
    inside = rad <= 1.0
    disc = np.where(inside[..., None], disc, np.array([0.55, 0.55, 0.55]))
    img = (np.clip(disc, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype(np.uint8)
    Image.fromarray(img).save(os.path.join(out, "eye_iris.png"))
    # same with a pupil (for the offline reference render): radius 0.30 of the iris
    pup = smooth(0.30, 0.26, rad)
    d2 = disc * (1 - pup[..., None]) + 0.01 * pup[..., None]
    Image.fromarray((np.clip(d2, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, "eye_iris_pupil.png"))
    # sclera: yellowish old white with fine red vessels; periodic so it can tile (EyeMaterial samples UV * 4)
    m = 1024
    base = np.array([0.66, 0.59, 0.47])  # old, yellowish sclera (linear albedo about 0.6, not paper white)
    f = np.random.default_rng(9).standard_normal((m, m)).astype(np.float32)
    lowf = ndi.gaussian_filter(f, 40, mode="wrap")
    lowf = (lowf - lowf.mean()) / lowf.std()
    ridge = 1 - np.abs(ndi.gaussian_filter(np.random.default_rng(10).standard_normal((m, m)).astype(np.float32), 6, mode="wrap") * 90)
    veins = smooth(0.90, 0.99, np.clip(ridge, 0, 1)) * smooth(-0.5, 0.8, lowf)
    sc = base[None, None, :] * (1 + 0.015 * lowf[..., None])
    sc = sc * (1 - 0.55 * veins[..., None] * np.array([0.1, 1.0, 1.0])) + 0.0
    sc[..., 0] += 0.06 * veins
    Image.fromarray((np.clip(sc, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, "eye_sclera.png"))
    # Baked single texture for StandardMaterial3D eyes (planar UV from the front, iris radius 0.2034 in UV).
    ir = 0.2034
    yy, xx = np.mgrid[0:n, 0:n]
    u = (xx + 0.5) / n
    v = (yy + 0.5) / n
    r_uv = np.hypot(u - 0.5, v - 0.5)
    scl = sc[(yy * 4) % m * m // n % m, (xx * 4) % m * m // n % m] if False else sc[((v * 4 * m).astype(int)) % m, ((u * 4 * m).astype(int)) % m]
    iu = np.clip(((u - 0.5) / (2 * ir) + 0.5) * n, 0, n - 1).astype(int)
    iv = np.clip(((v - 0.5) / (2 * ir) + 0.5) * n, 0, n - 1).astype(int)
    irr = d2[iv, iu]
    irr = irr * (1 - 0.38 * smooth(0.55, 0.15, iv / (n - 1.0)))[..., None]  # shade of the upper lid on the iris
    mask = smooth(ir * 1.02, ir * 0.97, r_uv)[..., None]
    # baked eye (planar UV): darker and more vascular towards the corners, redder in the tear duct, grey rim under the lids
    cdist = np.abs(u - 0.5)
    corner = smooth(0.14, 0.34, cdist)
    scl = scl * (1 - 0.30 * corner[..., None]) * (1 - 0.12 * smooth(0.12, 0.30, np.abs(v - 0.5))[..., None])
    scl = scl * (1 - 0.40 * smooth(0.60, 0.32, v)[..., None])  # shadow of the upper lid on the sclera (image v runs downwards)
    scl = scl + corner[..., None] * np.array([0.02, -0.02, 0.0])  # desaturated pink-red, not orange
    comp = scl * (1 - mask) + irr * mask
    Image.fromarray((np.clip(comp, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, "eye_albedo.png"))


if __name__ == "__main__":
    main(sys.argv[1])
