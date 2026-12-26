"""Puts the preview pictures of tests/preview.gd into one sheet. Usage: montage.py <folder> <output.png> [columns]"""

import glob
import os
import sys

from PIL import Image

folder, out = sys.argv[1], sys.argv[2]
columns = int(sys.argv[3]) if len(sys.argv) > 3 else 2
files = sorted(glob.glob(os.path.join(folder, "*.png")))
w, h = 512, 256
rows = (len(files) + columns - 1) // columns
sheet = Image.new("RGB", (w * columns, h * rows))
for i, f in enumerate(files):
    sheet.paste(Image.open(f).convert("RGB").resize((w, h), Image.LANCZOS), ((i % columns) * w, (i // columns) * h))
sheet.save(out)
