#!/usr/bin/env python3
"""Compare two folders of baked textures (same file names), for example from two graphics cards.

    godot --path packages/procedural-textures res://tests/measure.tscn -- /tmp/a 8     (GPU one)
    VK_ICD_FILENAMES=...lvp_icd.json godot ... -- /tmp/b 8                              (GPU two)
    python3 tests/compare_folders.py /tmp/a /tmp/b

Prints the PSNR (dB) and the largest per-pixel difference per file. Identical files print "same".
Needs Pillow and numpy. EXR files are skipped (compare them with the same tool after converting).
"""

import os
import sys

import numpy as np
from PIL import Image

a, b = sys.argv[1], sys.argv[2]
for name in sorted(os.listdir(a)):
    if not name.endswith(".png") or not os.path.exists(os.path.join(b, name)):
        continue
    x = np.asarray(Image.open(os.path.join(a, name)).convert("RGBA"), dtype=np.float64)
    y = np.asarray(Image.open(os.path.join(b, name)).convert("RGBA"), dtype=np.float64)
    if x.shape != y.shape:
        print(f"{name}: different size")
        continue
    mse = np.mean((x - y) ** 2)
    worst = int(np.max(np.abs(x - y)))
    if mse == 0:
        print(f"{name}: same")
    else:
        print(f"{name}: PSNR {10 * np.log10(255**2 / mse):.1f} dB, largest difference {worst}/255")
