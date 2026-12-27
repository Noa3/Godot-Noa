#!/usr/bin/env python3
"""Replaces the lettering of the engine's logo files and redraws the pictures made from it.

Usage:  python3 tools/godot-noa/branding/make_wordmark.py --from-text "GODOT-NOA" --to-text "GodotN"

The lettering of every logo SVG is one outlined path (quadratic curves), set in Inter Bold
(thirdparty/fonts/Inter_Bold.woff2, SIL OFL). The script finds these paths, keeps their size, left edge
and baseline, and swaps the text. It then redraws the PNGs that carry the lettering
(misc/logo/logo.png, logo_outlined.png, main/splash.png and its copies).

Needs: pip install fonttools brotli cairosvg pillow numpy
"""

import argparse
import io
import re
import sys
from pathlib import Path

import cairosvg
import numpy as np
from fontTools.pens.boundsPen import BoundsPen
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont
from PIL import Image

# Letter spacing of the logo lettering, in font units (the original lettering was set with a little tracking).
TRACKING = 40
# Font size that the logo files use for a lettering whose bounding box is `REF_*` units tall at scale 1.
UNITS_TO_SVG = 0.03954
# Where the lettering sits in main/splash.png (800x600): left edge, bottom of the letters, size (compared to the
# 1024 px logo), rows to clear.
SPLASH_LEFT, SPLASH_BOTTOM, SPLASH_SCALE, SPLASH_ROWS, SPLASH_COLOR = 237.0, 410.5, 0.617, (366, 418), "#e8e8e8"

SVG_FILES = [
    "misc/logo/logo.svg",
    "misc/logo/logo_dark.svg",
    "misc/logo/logo_outlined.svg",
    "misc/dist/html/logo.svg",
    "editor/icons/Logo.svg",
    "editor/icons/TitleBarLogo.svg",
    "tools/godot-noa/tests/boot_splash/logo.svg",
]
SPLASH_COPIES = [
    "platform/android/java/editor/src/horizonos/assets/vr_splash.png",
    "platform/android/java/editor/src/picoos/assets/vr_splash.png",
    "misc/dist/apple_embedded_xcode/godot_apple_embedded/Images.xcassets/SplashImage.imageset/splash@2x.png",
    "misc/dist/apple_embedded_xcode/godot_apple_embedded/Images.xcassets/SplashImage.imageset/splash@3x.png",
]


def _path_bbox(d):
    toks = re.findall(r"[MLHVQZ]|-?\d*\.?\d+", d)
    i, cmd, x, y, xs, ys = 0, None, 0.0, 0.0, [], []
    while i < len(toks):
        if re.match(r"[A-Z]", toks[i]):
            cmd = toks[i]
            i += 1
        if cmd == "Z":
            continue
        if cmd in "ML":
            x, y = float(toks[i]), float(toks[i + 1])
            i += 2
        elif cmd == "H":
            x = float(toks[i])
            i += 1
        elif cmd == "V":
            y = float(toks[i])
            i += 1
        elif cmd == "Q":
            x, y = float(toks[i + 2]), float(toks[i + 3])
            i += 4
        else:
            raise ValueError("unsupported path command " + str(cmd))
        xs.append(x)
        ys.append(y)
    return min(xs), min(ys), max(xs), max(ys)


class Lettering:
    def __init__(self, font_path):
        self.font = TTFont(font_path)
        self.glyphs = self.font.getGlyphSet()
        self.cmap = self.font.getBestCmap()
        self.hmtx = self.font["hmtx"]

    def path(self, text, scale, left, baseline):
        """Returns (path data, bounds) for `text` with its first glyph origin at `left` and its baseline at `baseline`."""
        pen = SVGPathPen(self.glyphs, ntos=lambda v: (f"{v:.2f}").rstrip("0").rstrip("."))
        bounds = BoundsPen(self.glyphs)
        x = 0
        for ch in text:
            name = self.cmap[ord(ch)]
            t = (scale, 0, 0, -scale, left + x * scale, baseline)
            self.glyphs[name].draw(TransformPen(pen, t))
            self.glyphs[name].draw(TransformPen(bounds, t))
            x += self.hmtx[name][0] + TRACKING
        return pen.getCommands(), bounds.bounds

    def bounds_at_unit(self, text):
        return self.path(text, UNITS_TO_SVG, 0, 0)[1]


def replace_in_svg(text, lettering, from_text, to_text):
    """Swaps every outlined lettering path (the ones with curve commands "Q") of an SVG."""
    ref = lettering.bounds_at_unit(from_text)
    ref_h, ref_left = ref[3] - ref[1], ref[0]

    def swap(m):
        d = m.group(2)
        if "Q" not in d:
            return m.group(0)
        x0, y0, x1, y1 = _path_bbox(d)
        k = (y1 - y0) / ref_h  # size of this file's lettering compared to the 1024 px logo
        base = y1 - ref[3] * k  # bounds[3] is the bottom (overshoot) of the old lettering, below the baseline
        new_d, _ = lettering.path(to_text, UNITS_TO_SVG * k, x0 - ref_left * k, base)
        return m.group(1) + new_d + '"'

    return re.sub(r'(<path [^>]*?d=")([^"]*)"', swap, text)


def render(svg_text, width):
    return Image.open(io.BytesIO(cairosvg.svg2png(bytestring=svg_text.encode(), output_width=width))).convert("RGBA")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--from-text", required=True)
    ap.add_argument("--to-text", required=True)
    ap.add_argument("--repo", default=str(Path(__file__).resolve().parents[3]))
    args = ap.parse_args()
    root = Path(args.repo)
    lettering = Lettering(root / "thirdparty/fonts/Inter_Bold.woff2")

    for rel in SVG_FILES:
        p = root / rel
        old = p.read_text()
        new = replace_in_svg(old, lettering, args.from_text, args.to_text)
        p.write_text(new)
        print("svg", rel, "changed" if new != old else "unchanged")

    # Pictures made from the SVGs.
    logo = render((root / "misc/logo/logo.svg").read_text(), 512)
    # Palette PNG: tests/core/io/test_pck_packer.cpp packs it and expects the pack to be 18000..27000 bytes.
    logo.quantize(colors=256, method=Image.Quantize.FASTOCTREE).save(root / "misc/logo/logo.png")
    render((root / "misc/logo/logo_outlined.svg").read_text(), 512).save(root / "misc/logo/logo_outlined.png")

    # Splash: clear the lettering rows, draw the new lettering in the same place.
    splash = np.array(Image.open(root / "main/splash.png").convert("RGBA"))
    y0, y1 = SPLASH_ROWS
    splash[y0:y1, :, :] = 0
    b = lettering.bounds_at_unit(args.to_text)
    d, _ = lettering.path(
        args.to_text,
        UNITS_TO_SVG * SPLASH_SCALE,
        SPLASH_LEFT - b[0] * SPLASH_SCALE,
        SPLASH_BOTTOM - b[3] * SPLASH_SCALE,
    )
    text = np.array(
        render(
            f'<svg xmlns="http://www.w3.org/2000/svg" width="800" height="600"><path fill="{SPLASH_COLOR}" d="{d}"/></svg>',
            800,
        )
    )
    splash[y0:y1, :, :] = text[y0:y1, :, :]
    out = Image.fromarray(splash, "RGBA")
    out.save(root / "main/splash.png")
    for rel in SPLASH_COPIES:
        out.save(root / rel)
    print("pngs redrawn")


if __name__ == "__main__":
    sys.exit(main())
