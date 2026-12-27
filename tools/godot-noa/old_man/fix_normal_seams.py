#!/usr/bin/env python3
"""Remove one-texel spikes from skin_normal.png (they sit along UV island seams and show as thin bright lines, for example across the nose flank).

A pixel is a spike when its x or y component differs by more than T (of 255) from the mean of its four neighbours. Spikes (grown by one texel) are
replaced by the mean of the non-spike pixels in a 7x7 window, then the vector is renormalised. Everything else stays bit-identical.
Usage: fix_normal_seams.py <in skin_normal.png> <out skin_normal.png> [T=30]
"""
import sys
import numpy as np
from PIL import Image

src, dst = sys.argv[1], sys.argv[2]
T = float(sys.argv[3]) if len(sys.argv) > 3 else 30.0
img = Image.open(src).convert("RGB")
a = np.asarray(img, np.uint8)
xy = a[..., :2].astype(np.float32)


def sh(v, dy, dx):
    return np.roll(np.roll(v, dy, 0), dx, 1)


nb = (sh(xy, 1, 0) + sh(xy, -1, 0) + sh(xy, 0, 1) + sh(xy, 0, -1)) / 4
spike = np.abs(xy - nb).max(-1) > T
grown = spike.copy()
for dy in (-1, 0, 1):
    for dx in (-1, 0, 1):
        grown |= sh(spike, dy, dx)
print("spikes", int(spike.sum()), "replaced", int(grown.sum()))
good = (~grown).astype(np.float32)
num = np.zeros_like(xy)
den = np.zeros(good.shape, np.float32)
for dy in range(-3, 4):
    for dx in range(-3, 4):
        num += sh(xy * good[..., None], dy, dx)
        den += sh(good, dy, dx)
fill = num / np.maximum(den, 1.0)[..., None]
ok = grown & (den > 0)
v = xy.copy()
v[ok] = fill[ok]
nx, ny = v[..., 0] / 127.5 - 1.0, v[..., 1] / 127.5 - 1.0
l = np.sqrt(nx * nx + ny * ny)
sc = np.where(l > 0.99, 0.99 / np.maximum(l, 1e-6), 1.0)
nx, ny = nx * sc, ny * sc
nz = np.sqrt(np.maximum(1.0 - nx * nx - ny * ny, 0.0))
out = a.copy()
m3 = ok
out[m3, 0] = np.clip(np.round((nx[m3] + 1.0) * 127.5), 0, 255)
out[m3, 1] = np.clip(np.round((ny[m3] + 1.0) * 127.5), 0, 255)
out[m3, 2] = np.clip(np.round((nz[m3] + 1.0) * 127.5), 0, 255)
Image.fromarray(out).save(dst)
