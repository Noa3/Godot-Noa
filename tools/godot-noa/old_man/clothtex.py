"""Tileable plain-weave cloth textures (grey albedo variation and a normal map), 1024 px = 2 cm, 48 threads per tile.
Usage: python clothtex.py <out dir>   writes cloth_albedo.png (multiplied with the base colour) and cloth_normal.png"""
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage as ndi


def main(out, n=1024, threads=48, seed=3):
    os.makedirs(out, exist_ok=True)
    rng = np.random.default_rng(seed)
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)
    cell = n / threads
    cx = (xx / cell) % 1.0
    cy = (yy / cell) % 1.0
    ix = np.floor(xx / cell).astype(int)
    iy = np.floor(yy / cell).astype(int)
    over = ((ix + iy) % 2) == 0                         # warp over weft in a checker pattern
    # thread height: a rounded bump along its own direction, flat across it
    warp = np.sin(np.pi * cx) ** 0.7                    # vertical threads vary along x
    weft = np.sin(np.pi * cy) ** 0.7
    h = np.where(over, warp, weft).astype(np.float32)
    # slubs: thread-wise thickness and colour noise
    col_w = ndi.gaussian_filter(rng.standard_normal((threads, 1)).astype(np.float32), 0.0) * 0.5
    thick = rng.standard_normal((threads, threads)).astype(np.float32)
    thick = ndi.gaussian_filter(thick, (0.5, 0.5), mode="wrap")
    tv = thick[iy % threads, ix % threads]
    h = h * (1 + 0.15 * tv)
    fine = ndi.gaussian_filter(rng.standard_normal((n, n)).astype(np.float32), 1.2, mode="wrap")
    h = h + 0.05 * fine / fine.std()
    alb = 0.80 + 0.10 * (h - h.mean()) / h.std() + 0.05 * tv
    alb = np.clip(alb, 0.3, 1.0)
    Image.fromarray((alb * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, "cloth_albedo.png"))
    gx = np.roll(h, -1, 1) - np.roll(h, 1, 1)
    gy = np.roll(h, -1, 0) - np.roll(h, 1, 0)
    s = 1.6
    nrm = np.stack([-gx * s, gy * s, np.ones_like(h)], -1)   # OpenGL convention (y up), like the skin normal maps
    nrm /= np.linalg.norm(nrm, axis=-1, keepdims=True)
    Image.fromarray(((nrm * 0.5 + 0.5) * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, "cloth_normal.png"))


if __name__ == "__main__":
    main(sys.argv[1])
