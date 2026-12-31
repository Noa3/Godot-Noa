"""Draws the layers of "Hana", the demo character, from shapes in code (original art, no outside pictures).

Writes transparent PNG layers and layers.json into the folder given as argument (default ./layers):
    python3 make_art.py layers
Needs Pillow and numpy. The layers are named by what they are, so the Puppeteer presets find them (see skills/create-figure/SKILL.md).
"""

import json
import os
import sys

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

W, H = 800, 1200
S = 3  # supersampling

SKIN = (253, 229, 208)
SKIN_SHADE = (236, 193, 172)
LINE = (96, 54, 62)
HAIR = (150, 88, 62)
HAIR_LIGHT = (205, 140, 96)
HAIR_DARK = (98, 54, 44)
JACKET = (48, 66, 112)
JACKET_LIGHT = (70, 92, 150)
BLOUSE = (250, 250, 252)
BOW = (206, 58, 74)
SKIRT = (44, 56, 98)
SKIRT_LINE = (96, 170, 176)
IRIS = (52, 150, 160)
IRIS_DARK = (28, 82, 100)

layers: list[tuple[str, str, Image.Image]] = []  # (name, group, image RGBA at S scale)


def sc(v):
    return [(x * S, y * S) for x, y in v]


def smooth(points, closed=True, per=14):
    """Catmull-Rom curve through the points."""
    pts = list(points)
    n = len(pts)
    out = []
    rng = range(n) if closed else range(n - 1)
    for i in rng:
        p0 = pts[(i - 1) % n] if closed or i > 0 else pts[i]
        p1 = pts[i]
        p2 = pts[(i + 1) % n]
        p3 = pts[(i + 2) % n] if closed or i + 2 < n else pts[(i + 1) % n]
        for k in range(per):
            t = k / per
            t2, t3 = t * t, t * t * t
            out.append(
                tuple(
                    0.5
                    * (
                        (2 * p1[j])
                        + (-p0[j] + p2[j]) * t
                        + (2 * p0[j] - 5 * p1[j] + 4 * p2[j] - p3[j]) * t2
                        + (-p0[j] + 3 * p1[j] - 3 * p2[j] + p3[j]) * t3
                    )
                    for j in range(2)
                )
            )
    if not closed:
        out.append(pts[-1])
    return out


def blank():
    return Image.new("RGBA", (W * S, H * S), (0, 0, 0, 0))


def mask_of(points):
    m = Image.new("L", (W * S, H * S), 0)
    ImageDraw.Draw(m).polygon(sc(points), fill=255)
    return m


def ellipse_mask(cx, cy, rx, ry, angle=0.0):
    m = Image.new("L", (W * S, H * S), 0)
    ImageDraw.Draw(m).ellipse([(cx - rx) * S, (cy - ry) * S, (cx + rx) * S, (cy + ry) * S], fill=255)
    if angle:
        m = m.rotate(-angle, center=(cx * S, cy * S), resample=Image.BICUBIC)
    return m


def gradient(top, bottom, y0, y1, color_fn=None):
    ys = np.linspace(0, 1, H * S)[:, None]
    t = np.clip((ys * H - y0) / max(y1 - y0, 1), 0, 1)
    arr = np.zeros((H * S, W * S, 4), dtype=np.float32)
    for c in range(3):
        arr[:, :, c] = top[c] * (1 - t) + bottom[c] * t
    arr[:, :, 3] = 255
    return arr


def paint(img, mask, arr):
    """Paint the float RGBA array into img where mask is set."""
    color = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGBA")
    color.putalpha(mask)
    img.alpha_composite(color)


def outline(img, mask, width=2.0, color=LINE, outer_only=True):
    k = int(width * S) * 2 + 1
    grown = mask.filter(ImageFilter.MaxFilter(k))
    ring = ImageChops.subtract(grown, mask) if outer_only else grown
    line = Image.new("RGBA", img.size, color + (255,))
    line.putalpha(ring)
    img.alpha_composite(line)


def stroke(img, points, width, color, closed=False, smooth_it=True, mask=None):
    pts = smooth(points, closed) if smooth_it else points
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    flat = [(x * S, y * S) for x, y in pts]
    d.line(flat, fill=color + (255,), width=max(1, int(width * S)), joint="curve")
    r = width * S / 2
    for x, y in (flat[0], flat[-1]):
        d.ellipse([x - r, y - r, x + r, y + r], fill=color + (255,))
    if mask is not None:
        a = ImageChops.multiply(layer.getchannel("A"), mask)
        layer.putalpha(a)
    img.alpha_composite(layer)


def shade_band(img, mask, band, color, alpha):
    """Darken/lighten the part of mask that lies inside band (another mask)."""
    inside = ImageChops.multiply(mask, band)
    layer = Image.new("RGBA", img.size, color + (0,))
    layer.putalpha(inside.point(lambda v: int(v * alpha)))
    img.alpha_composite(layer)


def add(name, group, img):
    layers.append((name, group, img))


def feather(mask, r):
    return mask.filter(ImageFilter.GaussianBlur(r * S))


# ---------------------------------------------------------------------------------------------------------------


def face_points():
    return [
        (400, 150),
        (468, 160),
        (527, 200),
        (552, 275),
        (548, 355),
        (525, 430),
        (480, 490),
        (430, 520),
        (400, 524),
        (370, 520),
        (320, 490),
        (275, 430),
        (252, 355),
        (248, 275),
        (273, 200),
        (332, 160),
    ]


def make_face():
    img = blank()
    # ears behind the face outline
    for sx in (-1, 1):
        m = ellipse_mask(400 + sx * 152, 360, 20, 34)
        paint(img, m, gradient(SKIN, SKIN_SHADE, 330, 395))
        outline(img, m, 2)
    fm = mask_of(smooth(face_points()))
    paint(img, fm, gradient((255, 236, 218), SKIN, 150, 524))
    # soft shade under the hair line and on the chin
    shade_band(img, fm, feather(mask_of([(240, 120), (560, 120), (560, 250), (240, 250)]), 18), SKIN_SHADE, 0.7)
    shade_band(img, fm, feather(ellipse_mask(400, 590, 130, 90), 10), SKIN_SHADE, 0.6)
    outline(img, fm, 2.2)
    return img


def make_blush():
    img = blank()
    for cx in (330, 470):
        m = feather(ellipse_mask(cx, 428, 38, 20), 9)
        layer = Image.new("RGBA", img.size, (240, 120, 130, 0))
        layer.putalpha(m.point(lambda v: int(v * 0.55)))
        img.alpha_composite(layer)
    return img


def make_eye(cx, mirror):
    img = blank()
    s = -1 if mirror else 1
    # almond shape: lashes thick on top
    top = [(cx - 44 * s, 366), (cx - 22 * s, 344), (cx + 8 * s, 338), (cx + 36 * s, 346), (cx + 48 * s, 362)]
    bottom = [(cx + 46 * s, 366), (cx + 24 * s, 386), (cx - 6 * s, 392), (cx - 32 * s, 384)]
    shape = mask_of(smooth(top + bottom))
    paint(img, shape, gradient((255, 255, 255), (232, 228, 240), 338, 392))
    shade_band(
        img,
        shape,
        feather(mask_of([(cx - 60, 330), (cx + 60, 330), (cx + 60, 352), (cx - 60, 352)]), 5),
        (150, 120, 150),
        0.55,
    )
    # upper lash line
    stroke(
        img,
        [(cx - 50 * s, 368), (cx - 24 * s, 343), (cx + 8 * s, 336), (cx + 40 * s, 345), (cx + 54 * s, 366)],
        6.5,
        (58, 34, 44),
        smooth_it=True,
    )
    stroke(img, [(cx - 46 * s, 354), (cx - 64 * s, 346)], 3.2, (58, 34, 44))
    stroke(img, [(cx - 30 * s, 387), (cx, 394), (cx + 30 * s, 386)], 2.6, (150, 98, 104))
    return img


def make_eye_closed(cx, mirror):
    """The eye when it is shut: a lash line on the lower lid that curves down, with the same flick at the outer corner."""
    img = blank()
    s = -1 if mirror else 1
    stroke(
        img,
        [(cx - 50 * s, 376), (cx - 26 * s, 389), (cx + 6 * s, 394), (cx + 36 * s, 389), (cx + 54 * s, 378)],
        6.0,
        (58, 34, 44),
    )
    stroke(img, [(cx - 46 * s, 376), (cx - 64 * s, 368)], 3.2, (58, 34, 44))
    return img


def make_iris(cx):
    img = blank()
    cy = 366
    m = ellipse_mask(cx, cy, 25, 27)
    arr = gradient(IRIS_DARK, (110, 205, 205), cy - 27, cy + 27)
    paint(img, m, arr)
    ring = ellipse_mask(cx, cy, 25, 27)
    outline(img, ring, 1.8, (36, 52, 70))
    paint(img, ellipse_mask(cx, cy + 1, 11, 13), np.full((H * S, W * S, 4), (14, 20, 34, 255), dtype=np.float32))
    paint(img, ellipse_mask(cx - 9, cy - 10, 7, 8), np.full((H * S, W * S, 4), (255, 255, 255, 255), dtype=np.float32))
    paint(
        img, ellipse_mask(cx + 9, cy + 11, 3.5, 3.5), np.full((H * S, W * S, 4), (255, 255, 255, 220), dtype=np.float32)
    )
    return img


def make_brow(cx, mirror):
    img = blank()
    s = -1 if mirror else 1
    stroke(img, [(cx - 44 * s, 312), (cx - 14 * s, 304), (cx + 22 * s, 302), (cx + 50 * s, 312)], 5.5, HAIR_DARK)
    return img


def make_nose():
    img = blank()
    stroke(img, [(396, 412), (391, 430), (402, 436)], 3.4, (170, 104, 100))
    return img


def make_mouth():
    img = blank()
    stroke(img, [(370, 462), (386, 470), (400, 472), (414, 470), (430, 462)], 5.5, (150, 56, 70))
    stroke(img, [(386, 482), (400, 485), (414, 482)], 3.2, (226, 150, 150))
    return img


def make_mouth_open():
    img = blank()
    m = mask_of(
        smooth([(372, 462), (386, 458), (400, 459), (414, 458), (428, 462), (422, 482), (400, 494), (378, 482)])
    )
    paint(img, m, gradient((120, 30, 52), (168, 62, 82), 458, 494))
    inner = ellipse_mask(400, 484, 15, 8)
    paint(img, ImageChops.multiply(m, inner), np.full((H * S, W * S, 4), (232, 110, 120, 255), dtype=np.float32))
    teeth = mask_of([(378, 458), (422, 458), (420, 468), (380, 468)])
    paint(img, ImageChops.multiply(m, teeth), np.full((H * S, W * S, 4), (252, 248, 248, 255), dtype=np.float32))
    outline(img, m, 2.2, (110, 40, 56))
    return img


def hair_fill(img, mask, y0, y1, strands):
    paint(img, mask, gradient(HAIR_LIGHT, HAIR_DARK, y0, y1))
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    for pts, w, col in strands:
        flat = [(x * S, y * S) for x, y in smooth(pts, False)]
        d.line(flat, fill=col + (255,), width=int(w * S), joint="curve")
    a = ImageChops.multiply(layer.getchannel("A"), mask)
    layer.putalpha(a)
    img.alpha_composite(layer)
    outline(img, mask, 2.4, HAIR_DARK)


def make_hair_back():
    img = blank()
    pts = [
        (400, 96),
        (500, 112),
        (586, 170),
        (626, 270),
        (640, 400),
        (650, 560),
        (664, 720),
        (650, 880),
        (618, 960),
        (560, 930),
        (520, 990),
        (470, 940),
        (400, 1000),
        (330, 940),
        (280, 990),
        (240, 930),
        (182, 960),
        (150, 880),
        (136, 720),
        (150, 560),
        (160, 400),
        (174, 270),
        (214, 170),
        (300, 112),
    ]
    m = mask_of(smooth(pts, per=10))
    strands = []
    for i, x in enumerate(range(190, 620, 44)):
        strands.append((
            [(x, 200 + 20 * (i % 3)), (x + 6 * ((i % 2) * 2 - 1), 500), (x - 4, 780 + 30 * (i % 3)), (x + 2, 930)],
            4,
            HAIR_DARK if i % 2 else HAIR,
        ))
    hair_fill(img, m, 96, 1000, strands)
    return img


def make_hair_side(cx, mirror):
    s = -1 if mirror else 1
    img = blank()
    x0 = cx
    pts = [
        (x0 + 18 * s, 232),
        (x0 + 30 * s, 300),
        (x0 + 30 * s, 420),
        (x0 + 32 * s, 560),
        (x0 + 24 * s, 690),
        (x0 + 4 * s, 790),
        (x0 - 18 * s, 700),
        (x0 - 30 * s, 560),
        (x0 - 34 * s, 420),
        (x0 - 30 * s, 300),
        (x0 - 12 * s, 236),
    ]
    m = mask_of(smooth(pts, per=10))
    strands = [
        ([(x0 + k * s, 260), (x0 + (k + 2) * s, 480), (x0 + (k - 4) * s, 680)], 3.4, HAIR_DARK if k % 2 else HAIR_LIGHT)
        for k in (-18, -6, 6, 18)
    ]
    hair_fill(img, m, 232, 790, strands)
    return img


def make_hair_front():
    img = blank()
    pts = [
        (400, 112),
        (480, 122),
        (544, 168),
        (566, 250),
        (560, 304),
        (538, 268),
        (518, 312),
        (486, 258),
        (462, 298),
        (432, 240),
        (400, 286),
        (368, 240),
        (338, 298),
        (314, 258),
        (282, 312),
        (262, 268),
        (240, 304),
        (234, 250),
        (256, 168),
        (320, 122),
    ]
    m = mask_of(smooth(pts, per=8))
    strands = [
        ([(400, 128), (400 + dx * 0.6, 190), (400 + dx, 262)], 3.6, HAIR_DARK if i % 2 else HAIR_LIGHT)
        for i, dx in enumerate(range(-150, 160, 38))
    ]
    hair_fill(img, m, 112, 312, strands)
    # a highlight band
    shade_band(
        img,
        m,
        feather(mask_of(smooth([(290, 150), (400, 128), (500, 150), (480, 176), (400, 160), (320, 178)])), 3),
        (255, 230, 190),
        0.55,
    )
    return img


def make_ribbon():
    img = blank()
    for sx in (-1, 1):
        pts = [(400 + sx * 6, 134), (400 + sx * 60, 108), (400 + sx * 96, 132), (400 + sx * 62, 166)]
        m = mask_of(smooth(pts, per=10))
        paint(img, m, gradient((232, 96, 108), BOW, 110, 166))
        outline(img, m, 2, (120, 30, 44))
    k = ellipse_mask(400, 136, 15, 15)
    paint(img, k, gradient((244, 120, 128), (190, 44, 62), 120, 152))
    outline(img, k, 2, (120, 30, 44))
    return img


def make_torso():
    img = blank()
    # neck
    neck = mask_of(smooth([(364, 490), (436, 490), (440, 570), (470, 600), (330, 600), (360, 570)], per=8))
    paint(img, neck, gradient(SKIN, SKIN_SHADE, 490, 600))
    shade_band(img, neck, feather(mask_of([(340, 480), (460, 480), (460, 540), (340, 540)]), 8), (190, 130, 120), 0.5)
    outline(img, neck, 2)
    # jacket
    body = mask_of(
        smooth(
            [
                (330, 582),
                (400, 600),
                (470, 582),
                (540, 600),
                (566, 680),
                (556, 790),
                (548, 842),
                (400, 856),
                (252, 842),
                (244, 790),
                (234, 680),
                (260, 600),
            ],
            per=10,
        )
    )
    paint(img, body, gradient(JACKET_LIGHT, JACKET, 580, 850))
    outline(img, body, 2.4, (24, 32, 62))
    # a narrow shirt V inside the jacket, lapels of the jacket, and a flat white collar around the neck
    v = mask_of([(364, 586), (436, 586), (400, 696)])
    paint(img, v, gradient(BLOUSE, (226, 228, 238), 586, 696))
    outline(img, v, 1.6, (60, 70, 110))
    for sx in (-1, 1):
        lapel = mask_of(
            smooth([(400 + sx * 34, 590), (400 + sx * 96, 598), (400 + sx * 80, 668), (400 + sx * 12, 716)], per=6)
        )
        paint(img, lapel, gradient(JACKET_LIGHT, (58, 78, 130), 590, 716))
        outline(img, lapel, 1.8, (24, 32, 62))
        collar = mask_of(
            smooth(
                [
                    (400 + sx * 6, 596),
                    (400 + sx * 52, 584),
                    (400 + sx * 74, 606),
                    (400 + sx * 40, 640),
                    (400 + sx * 14, 626),
                ],
                per=6,
            )
        )
        paint(img, collar, gradient((255, 255, 255), (226, 230, 242), 584, 640))
        outline(img, collar, 1.6, (60, 70, 110))
    # buttons and seam
    for y in (770, 810):
        m = ellipse_mask(400, y, 7, 7)
        paint(img, m, np.full((H * S, W * S, 4), (224, 190, 100, 255), dtype=np.float32))
        outline(img, m, 1.4, (96, 70, 30))
    stroke(img, [(400, 716), (400, 852)], 1.6, (24, 32, 62))
    # bow
    for sx in (-1, 1):
        wing = mask_of(
            smooth(
                [
                    (400 + sx * 6, 700),
                    (400 + sx * 54, 676),
                    (400 + sx * 70, 720),
                    (400 + sx * 50, 746),
                    (400 + sx * 8, 716),
                ],
                per=10,
            )
        )
        paint(img, wing, gradient((228, 90, 104), BOW, 676, 746))
        outline(img, wing, 1.8, (120, 30, 44))
    knot = ellipse_mask(400, 708, 15, 15)
    paint(img, knot, gradient((238, 110, 120), (180, 40, 58), 694, 722))
    outline(img, knot, 1.8, (120, 30, 44))
    return img


def make_arm(cx, mirror):
    s = -1 if mirror else 1
    img = blank()
    sleeve = mask_of(
        smooth(
            [
                (cx - 28 * s, 600),
                (cx + 30 * s, 606),
                (cx + 44 * s, 700),
                (cx + 40 * s, 790),
                (cx - 24 * s, 790),
                (cx - 34 * s, 700),
            ],
            per=10,
        )
    )
    paint(img, sleeve, gradient(JACKET_LIGHT, JACKET, 600, 790))
    outline(img, sleeve, 2.4, (24, 32, 62))
    stroke(img, [(cx - 26 * s, 772), (cx + 40 * s, 772)], 5, BLOUSE, smooth_it=False)
    hand = mask_of(
        smooth(
            [
                (cx - 24 * s, 790),
                (cx + 30 * s, 790),
                (cx + 34 * s, 836),
                (cx + 24 * s, 872),
                (cx - 2 * s, 884),
                (cx - 22 * s, 868),
                (cx - 28 * s, 830),
            ],
            per=8,
        )
    )
    thumb = mask_of(smooth([(cx + 26 * s, 812), (cx + 50 * s, 834), (cx + 46 * s, 864), (cx + 28 * s, 856)], per=8))
    both = ImageChops.lighter(hand, thumb)
    paint(img, both, gradient(SKIN, SKIN_SHADE, 790, 884))
    outline(img, both, 2)
    stroke(img, [(cx + 26 * s, 826), (cx + 36 * s, 850)], 1.6, (190, 130, 120))
    for k in (-10, 4):
        stroke(img, [(cx + k * s, 850), (cx + (k + 2) * s, 876)], 1.6, (190, 130, 120))
    return img


def make_skirt():
    img = blank()
    hem = [(560 - i * 40, 1062 + (6 if i % 2 else -2)) for i in range(0, 9)]
    pts = (
        [(268, 836), (400, 846), (532, 836), (592, 950), (618, 1060)]
        + [(x, y) for x, y in hem[1:-1]]
        + [(182, 1060), (208, 950)]
    )
    m = mask_of(smooth(pts, per=8))
    arr = gradient((70, 84, 140), (36, 46, 84), 836, 1066)
    yy, xx = np.mgrid[0 : H * S, 0 : W * S].astype(np.float32) / S
    plaid = 0.5 + 0.5 * np.sin(xx * 0.26) * np.sin(yy * 0.26 + 0.7)
    for c in range(3):
        arr[:, :, c] = arr[:, :, c] + plaid * (SKIRT_LINE[c] - arr[:, :, c]) * 0.0
    lines = (np.abs(np.sin(xx * 0.18)) < 0.07) | (np.abs(np.sin(yy * 0.18 + 1.0)) < 0.07)
    for c in range(3):
        arr[:, :, c] = np.where(lines, arr[:, :, c] * 0.55 + SKIRT_LINE[c] * 0.45, arr[:, :, c])
    # pleats: darker and lighter vertical folds that flare out
    fold = np.sin(((xx - 400) / (0.55 + np.clip((yy - 836) / 560.0, 0, 1))) * 0.085)
    for c in range(3):
        arr[:, :, c] = arr[:, :, c] * (1.0 + 0.16 * fold)
    paint(img, m, arr)
    outline(img, m, 2.4, (20, 26, 52))
    # waistband
    wb = mask_of([(268, 826), (532, 826), (536, 852), (264, 852)])
    paint(img, wb, gradient(JACKET_LIGHT, JACKET, 826, 852))
    outline(img, wb, 2, (24, 32, 62))
    return img


def make_legs():
    img = blank()
    for cx in (350, 450):
        leg = mask_of(
            smooth(
                [(cx - 28, 1040), (cx + 28, 1040), (cx + 24, 1128), (cx + 22, 1150), (cx - 22, 1150), (cx - 24, 1128)],
                per=8,
            )
        )
        paint(img, leg, gradient(SKIN, SKIN_SHADE, 1040, 1150))
        outline(img, leg, 2)
        sock = mask_of([(cx - 25, 1092), (cx + 25, 1092), (cx + 22, 1150), (cx - 22, 1150)])
        paint(img, sock, gradient((255, 255, 255), (222, 226, 236), 1092, 1150))
        outline(img, sock, 2)
        shoe = mask_of(
            smooth(
                [(cx - 24, 1146), (cx + 22, 1146), (cx + 40, 1176), (cx + 38, 1190), (cx - 34, 1190), (cx - 34, 1170)],
                per=8,
            )
        )
        paint(img, shoe, gradient((92, 60, 56), (50, 32, 34), 1146, 1190))
        outline(img, shoe, 2, (28, 18, 20))
    return img


# ---------------------------------------------------------------------------------------------------------------


def main(out):
    os.makedirs(out, exist_ok=True)
    add("Hair back", "Head", make_hair_back())
    add("Legs", "Body", make_legs())
    add("Skirt", "Body", make_skirt())
    add("Torso", "Body", make_torso())
    add("Arm L", "Body", make_arm(258, False))
    add("Arm R", "Body", make_arm(542, True))
    add("Face", "Head", make_face())
    add("Blush", "Head", make_blush())
    add("Eye L", "Head", make_eye(335, False))
    add("Eye R", "Head", make_eye(465, True))
    add("Eye closed L", "Head", make_eye_closed(335, False))
    add("Eye closed R", "Head", make_eye_closed(465, True))
    add("Iris L", "Head", make_iris(337))
    add("Iris R", "Head", make_iris(463))
    add("Brow L", "Head", make_brow(335, False))
    add("Brow R", "Head", make_brow(465, True))
    add("Nose", "Head", make_nose())
    add("Mouth open", "Head", make_mouth_open())
    add("Mouth", "Head", make_mouth())
    add("Hair side L", "Head", make_hair_side(220, False))
    add("Hair side R", "Head", make_hair_side(580, True))
    add("Hair front", "Head", make_hair_front())
    add("Hair front ribbon", "Head", make_ribbon())
    entries = []
    for name, group, img in layers:
        small = img.resize((W, H), Image.LANCZOS)
        box = small.getchannel("A").point(lambda v: 255 if v > 2 else 0).getbbox()
        if box is None:
            continue
        crop = small.crop(box)
        file = name.lower().replace(" ", "_") + ".png"
        crop.save(os.path.join(out, file))
        entries.append({"name": name, "file": file, "x": box[0], "y": box[1], "group": group})
    with open(os.path.join(out, "layers.json"), "w") as f:
        json.dump({"width": W, "height": H, "layers": entries}, f, indent=1)
    # a flat preview for people (not used by the figure)
    flat = Image.new("RGBA", (W, H), (226, 232, 240, 255))
    for name, group, img in layers:
        flat.alpha_composite(img.resize((W, H), Image.LANCZOS))
    flat.convert("RGB").save(os.path.join(out, "_preview.png"))
    print(f"wrote {len(entries)} layers to {out}")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "layers")
