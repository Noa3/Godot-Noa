#!/usr/bin/env python3
"""Writes sheet.png (four colored shapes on a transparent 128x64 image) next to this script."""

from pathlib import Path

from PIL import Image, ImageDraw

im = Image.new("RGBA", (128, 64), (0, 0, 0, 0))
d = ImageDraw.Draw(im)
d.rectangle((4, 4, 27, 27), fill=(220, 60, 60, 255))
d.ellipse((36, 6, 60, 30), fill=(60, 200, 90, 255))
d.rectangle((70, 10, 100, 40), fill=(70, 110, 230, 255))
d.polygon([(8, 60), (30, 36), (52, 60)], fill=(240, 200, 40, 255))
im.save(Path(__file__).with_name("sheet.png"))
