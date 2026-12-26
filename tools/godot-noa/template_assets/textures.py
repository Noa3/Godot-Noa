# ruff: noqa: UP031
"""Procedural, tileable PBR textures (own work, no external assets). Writes albedo/normal/roughness PNGs."""

import os
import sys

import numpy as np
from PIL import Image

OUT = sys.argv[1]
os.makedirs(OUT, exist_ok=True)
rng = np.random.default_rng(1234)


def fbm(n, beta=2.0, seed=None, cutoff=0):
    """Tileable fractal noise in [0,1] via FFT filtering."""
    r = np.random.default_rng(seed) if seed is not None else rng
    f = np.fft.fft2(r.standard_normal((n, n)))
    fy = np.fft.fftfreq(n)[:, None]
    fx = np.fft.fftfreq(n)[None, :]
    k = np.sqrt(fx**2 + fy**2)
    k[0, 0] = 1
    f *= 1.0 / (k ** (beta / 2))
    f[0, 0] = 0
    if cutoff:
        f *= k * n > cutoff
    a = np.real(np.fft.ifft2(f))
    a = (a - a.min()) / (a.max() - a.min() + 1e-9)
    return a


def normal_from_height(h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * strength
    nz = np.ones_like(h)
    ln = np.sqrt(dx**2 + dy**2 + nz**2)
    # Godot: +X right, +Y up in tangent space (OpenGL), image y goes down.
    nx, ny, nzz = -dx / ln, dy / ln, nz / ln
    return np.stack([nx * 0.5 + 0.5, ny * 0.5 + 0.5, nzz * 0.5 + 0.5], -1)


def save(name, arr):
    arr = np.clip(arr, 0, 1)
    img = (arr * 255 + 0.5).astype(np.uint8)
    if img.ndim == 2:
        Image.fromarray(img, "L").save(os.path.join(OUT, name), optimize=True)
    else:
        Image.fromarray(img, "RGB").save(os.path.join(OUT, name), optimize=True)


def srgb_to_lin(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def tiles(n, cols, rows, grout, rngseed):
    """Returns tile-id map, grout mask (1 inside tile), local gradient for bevel."""
    ys, xs = np.mgrid[0:n, 0:n]
    tw, th = n / cols, n / rows
    cx = (xs % tw) / tw
    cy = (ys % th) / th
    tid = (ys // th).astype(int) * cols + (xs // tw).astype(int)
    d = np.minimum(np.minimum(cx, 1 - cx) * tw, np.minimum(cy, 1 - cy) * th)  # distance to edge in px
    return tid, d


# ---------------------------------------------------------------- stone floor tiles
def floor_tiles(n=1024):
    cols = rows = 4
    tid, d = tiles(n, cols, rows, 5, 1)
    r = np.random.default_rng(7)
    tint = r.uniform(0.9, 1.08, cols * rows)[tid]
    warm = r.uniform(-0.012, 0.012, (cols * rows, 3))[tid]
    grain = fbm(n, 2.4, 11)
    big = fbm(n, 3.2, 12)
    base = np.array([0.66, 0.60, 0.52])
    alb = base[None, None, :] * tint[..., None] + warm
    alb *= (0.88 + 0.24 * grain[..., None]) * (0.94 + 0.12 * big[..., None])
    grout_px = 7
    inside = np.clip((d - grout_px * 0.5) / 3.0, 0, 1)
    grout_col = np.array([0.30, 0.28, 0.25])
    alb = alb * inside[..., None] + grout_col[None, None, :] * (1 - inside[..., None])
    height = 0.55 * inside + 0.12 * grain + 0.05 * big
    bevel = np.clip((d - grout_px * 0.5) / 12.0, 0, 1) ** 0.5
    height = height * 0.6 + 0.4 * bevel * inside
    rough = 0.55 + 0.25 * fbm(n, 2.0, 13) + (1 - inside) * 0.2
    save("floor_tiles_albedo.png", alb)
    save("floor_tiles_normal.png", normal_from_height(height, 6.0))
    save("floor_tiles_roughness.png", rough)


# ---------------------------------------------------------------- brick wall
def bricks(n=1024):
    rows = 16
    cols = 8
    ys, xs = np.mgrid[0:n, 0:n]
    bh = n / rows
    bw = n / cols
    row = (ys // bh).astype(int)
    xo = xs + (row % 2) * bw * 0.5
    col = ((xo // bw).astype(int)) % cols
    cx = (xo % bw) / bw
    cy = (ys % bh) / bh
    d = np.minimum(np.minimum(cx, 1 - cx) * bw, np.minimum(cy, 1 - cy) * bh)
    r = np.random.default_rng(21)
    brick_id = row * cols + col
    var = r.uniform(0, 1, rows * cols)[brick_id]
    c1 = np.array([0.55, 0.22, 0.15])
    c2 = np.array([0.42, 0.17, 0.12])
    c3 = np.array([0.68, 0.36, 0.24])
    t = var[..., None]
    alb = np.where(t < 0.5, c1 + (c2 - c1) * (t / 0.5), c1 + (c3 - c1) * ((t - 0.5) / 0.5))
    grain = fbm(n, 2.2, 31)
    big = fbm(n, 3.0, 32)
    alb = alb * (0.80 + 0.40 * grain[..., None]) * (0.92 + 0.16 * big[..., None])
    mortar = np.array([0.55, 0.53, 0.49]) * (0.85 + 0.3 * fbm(n, 1.6, 33))[..., None]
    inside = np.clip((d - 4.0) / 3.0, 0, 1)
    alb = alb * inside[..., None] + mortar * (1 - inside[..., None])
    height = inside * (0.65 + 0.25 * grain) + (1 - inside) * 0.1
    rough = 0.78 + 0.18 * fbm(n, 1.8, 34)
    save("brick_albedo.png", alb)
    save("brick_normal.png", normal_from_height(height, 7.0))
    save("brick_roughness.png", rough)


# ---------------------------------------------------------------- wood planks
def wood(n=1024):
    planks = 6
    ys, xs = np.mgrid[0:n, 0:n]
    pw = n / planks
    pid = (xs // pw).astype(int)
    r = np.random.default_rng(41)
    tint = r.uniform(0.8, 1.15, planks)[pid]
    shift = r.uniform(0, n, planks)[pid]
    cx = (xs % pw) / pw
    # grain: stretched noise along y, with rings
    g = fbm(n, 2.6, 42)
    warp = fbm(n, 3.0, 43)
    lines = 0.5 + 0.5 * np.sin((xs / n) * 2 * np.pi * planks * 14 + warp * 14 + g * 3 + shift * 0.01)
    streak = fbm(n, 1.4, 44)
    light = np.array([0.62, 0.42, 0.24])
    dark = np.array([0.38, 0.23, 0.12])
    t = (0.55 * lines + 0.45 * streak)[..., None]
    alb = (dark + (light - dark) * t) * tint[..., None]
    gap = np.minimum(cx, 1 - cx) * pw
    inside = np.clip((gap - 1.5) / 2.5, 0, 1)
    alb = alb * (0.35 + 0.65 * inside[..., None])
    height = 0.5 * inside + 0.15 * lines + 0.05 * streak
    rough = 0.45 + 0.25 * streak + (1 - inside) * 0.3
    save("wood_albedo.png", alb)
    save("wood_normal.png", normal_from_height(height, 3.5))
    save("wood_roughness.png", rough)


# ---------------------------------------------------------------- plaster / concrete
def plaster(n=512):
    g = fbm(n, 2.6, 51)
    b = fbm(n, 3.4, 52)
    f = fbm(n, 1.5, 53)
    alb = np.array([0.80, 0.78, 0.74])[None, None, :] * (0.90 + 0.12 * g[..., None]) * (0.95 + 0.08 * b[..., None])
    height = 0.6 * g + 0.4 * f
    rough = 0.82 + 0.12 * f
    save("plaster_albedo.png", alb)
    save("plaster_normal.png", normal_from_height(height, 2.5))
    save("plaster_roughness.png", rough)


# ---------------------------------------------------------------- grass meadow
def grass(n=1024):
    fine = fbm(n, 0.9, 61)  # blade-like speckle
    mid = fbm(n, 2.0, 62)
    big = fbm(n, 3.0, 63)
    dry = fbm(n, 3.4, 64)
    green = np.array([0.20, 0.34, 0.10])
    lush = np.array([0.30, 0.46, 0.14])
    yellow = np.array([0.46, 0.46, 0.20])
    t = np.clip((big - 0.25) * 1.6, 0, 1)[..., None]
    alb = green + (lush - green) * t
    dry_t = np.clip((dry - 0.58) * 3.0, 0, 1)[..., None]
    alb = alb + (yellow - alb) * dry_t * 0.7
    alb = alb * (0.62 + 0.62 * fine[..., None]) * (0.9 + 0.2 * mid[..., None])
    height = 0.7 * fine + 0.3 * mid
    rough = 0.82 + 0.15 * fine
    save("grass_albedo.png", alb)
    save("grass_normal.png", normal_from_height(height, 5.0))
    save("grass_roughness.png", rough)


# ---------------------------------------------------------------- rock
def rock(n=1024):
    base = fbm(n, 2.4, 71)
    detail = fbm(n, 1.4, 72)
    ridged = 1.0 - np.abs(2.0 * fbm(n, 2.8, 73) - 1.0)
    cracks = np.clip((ridged - 0.9) * 10.0, 0, 1)
    c1 = np.array([0.34, 0.33, 0.31])
    c2 = np.array([0.52, 0.49, 0.44])
    alb = c1 + (c2 - c1) * base[..., None]
    alb = alb * (0.82 + 0.3 * detail[..., None]) * (1.0 - 0.55 * cracks[..., None])
    height = 0.5 * base + 0.25 * detail + 0.3 * ridged - 0.4 * cracks
    rough = 0.72 + 0.22 * detail
    save("rock_albedo.png", alb)
    save("rock_normal.png", normal_from_height(height, 5.5))
    save("rock_roughness.png", rough)


floor_tiles()
bricks()
wood()
plaster()
grass()
rock()
