#!/usr/bin/env python3
"""Compare two screenshot folders (reference vs BBMesh) frame by frame, and report
temporal change (popping indicator): per-frame count of pixels that differ from the
reference by more than a tolerance, and how much that count jumps between frames.
Usage: compare_shots.py shots_normal shots_bb [tolerance=8]"""

import os
import sys

import numpy as np
from PIL import Image

ref_dir, test_dir = sys.argv[1], sys.argv[2]
tol = int(sys.argv[3]) if len(sys.argv) > 3 else 8
names = sorted(f for f in os.listdir(ref_dir) if f.endswith(".png") and os.path.exists(os.path.join(test_dir, f)))
diffs, prev = [], None
temporal = []
for n in names:
    a = np.asarray(Image.open(os.path.join(ref_dir, n)).convert("RGB")).astype(np.int16)
    b = np.asarray(Image.open(os.path.join(test_dir, n)).convert("RGB")).astype(np.int16)
    d = np.abs(a - b).max(axis=2) > tol
    diffs.append(int(d.sum()))
    if prev is not None:
        temporal.append(int((d ^ prev).sum()))
    prev = d
print("frames", len(names))
if names:
    print(f"differing pixels vs reference: mean {np.mean(diffs):.0f} max {max(diffs)}")
if temporal:
    print(
        f"frame-to-frame change of the difference mask (popping indicator): mean {np.mean(temporal):.0f} max {max(temporal)}"
    )
