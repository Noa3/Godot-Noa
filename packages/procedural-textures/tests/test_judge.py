#!/usr/bin/env python3
"""Self test for tools/texture_judge.py with synthetic maps (no scans needed). Usage: python3 tests/test_judge.py"""

import os
import sys
import tempfile

import numpy as np
from PIL import Image, ImageFilter

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
import texture_judge as tj  # noqa: E402


def write_material(folder, name, height, tint=(0.6, 0.5, 0.4)):
    n = height.shape[0]
    gy, gx = np.gradient(height * 8.0)
    nm = np.stack([-gx * n / 64.0, -gy * n / 64.0, np.ones_like(height)], axis=2)
    nm /= np.linalg.norm(nm, axis=2, keepdims=True)
    albedo = np.clip(height[:, :, None] * 0.6 + np.array(tint)[None, None, :] * 0.7, 0, 1)
    save = lambda a, suffix: Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).save(os.path.join(folder, name + "_" + suffix + ".png"))
    save(albedo, "albedo")
    save(nm * 0.5 + 0.5, "normal")
    save(np.full((n, n), 0.7), "rough")
    save(height, "height")


def noise(n, seed, octaves=8, falloff=0.6):
    rng = np.random.default_rng(seed)
    out = np.zeros((n, n))
    for o in range(octaves):
        c = 2 ** (o + 2)
        g = rng.random((c, c))
        im = Image.fromarray((g * 255).astype(np.uint8)).resize((n, n), Image.BICUBIC)
        out += np.asarray(im, dtype=np.float64) / 255.0 * (falloff**o)
    out -= out.min()
    return out / out.max()


def main():
    n = 256
    with tempfile.TemporaryDirectory() as d:
        a = noise(n, 1)
        write_material(d, "a", a)
        write_material(d, "same", a)
        write_material(d, "other_piece", noise(n, 2))
        blurred = np.asarray(Image.fromarray((a * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(4)), dtype=np.float64) / 255.0
        write_material(d, "blurred", blurred)
        m = lambda name: tj.measure(tj.Material(os.path.join(d, name), n))
        ma, same, other, blur = m("a"), m("same"), m("other_piece"), m("blurred")
        d_same = tj.compare(ma, same)
        d_other = tj.compare(ma, other)
        d_blur = tj.compare(ma, blur)
        assert d_same["brightness_bands_db"] < 1e-6 and d_same["slope_bands_db"] < 1e-6, d_same
        assert d_other["brightness_bands_db"] < 5 and d_other["slope_bands_db"] < 5, d_other
        assert d_blur["slope_bands_db"] > 8, d_blur  # blur removes the fine bands: the judge must notice
        assert d_blur["slope_bands_db"] > 3 * d_other["slope_bands_db"]
    print("judge self test ok")


if __name__ == "__main__":
    main()
