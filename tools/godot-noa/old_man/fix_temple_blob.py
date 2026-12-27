#!/usr/bin/env python3
"""Remove the one stray spot in skin_ao / skin_roughness / skin_normal at the end of the crow's-feet grooves on the left temple (tex x~1199, y~2948).

It is a dark AO blob (~160 texels) with a smooth roughness blob and a strong normal tilt; it shows as two or three bright horizontal streaks on the temple
(a mirror-like groove end) in every picture. The texels are re-filled from their surroundings (diffusion), the three maps change only there.
Usage: fix_temple_blob.py <tex dir in> <tex dir out>   (the out dir must already hold a copy of the textures)
"""
import os
import sys
import numpy as np
from PIL import Image
from scipy import ndimage as ndi

src, dst = sys.argv[1], sys.argv[2]
X0, X1, Y0, Y1 = 1160, 1240, 2915, 2985
ao = np.asarray(Image.open(os.path.join(src, "skin_ao.png")).convert("L"), np.uint8)
win = np.zeros(ao.shape, bool)
win[Y0:Y1, X0:X1] = True
mask = ndi.binary_dilation((ao < 170) & win, iterations=6) & win
print("masked texels", int(mask.sum()))
for name in ("skin_ao", "skin_roughness", "skin_normal"):
    im = Image.open(os.path.join(src, name + ".png"))
    a = np.asarray(im.convert("RGB"), np.float32).copy()
    ys, xs = np.nonzero(mask)
    y0, y1, x0, x1 = ys.min() - 8, ys.max() + 9, xs.min() - 8, xs.max() + 9
    sub = a[y0:y1, x0:x1]
    m = mask[y0:y1, x0:x1]
    for _ in range(400):   # diffusion: masked texels become the mean of their four neighbours
        nb = (np.roll(sub, 1, 0) + np.roll(sub, -1, 0) + np.roll(sub, 1, 1) + np.roll(sub, -1, 1)) / 4
        sub[m] = nb[m]
    a[y0:y1, x0:x1] = sub
    out = np.clip(np.round(a), 0, 255).astype(np.uint8)
    if im.mode == "L":
        Image.fromarray(out[..., 0]).save(os.path.join(dst, name + ".png"))
    else:
        Image.fromarray(out).save(os.path.join(dst, name + ".png"))
    print("patched", name)
