#!/usr/bin/env python3
"""Makes a small project that loads 24 streamed 2048x2048 textures, for measuring the texture reload path.

Usage: make_project.py <empty folder>
Then: godot --headless --path <folder> --import
      godot --path <folder> --rendering-driver vulkan -s bench.gd
See README.md next to this file.
"""

import os
import shutil
import sys

import numpy as np
from PIL import Image

COUNT = 24
SIZE = 2048


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    out = sys.argv[1]
    os.makedirs(os.path.join(out, "tex"), exist_ok=True)
    rng = np.random.default_rng(1)
    for i in range(COUNT):
        base = rng.integers(0, 255, (SIZE // 16, SIZE // 16, 3), dtype=np.uint8)
        img = np.kron(base, np.ones((16, 16, 1), dtype=np.uint8))
        img = (img.astype(np.int16) + rng.integers(-20, 20, (SIZE, SIZE, 3))).clip(0, 255).astype(np.uint8)
        Image.fromarray(img).save(os.path.join(out, "tex", f"t{i}.png"))
        with open(os.path.join(out, "tex", f"t{i}.png.import"), "w") as f:
            f.write(
                f"""[remap]

importer="streamed_texture_2d"
type="StreamedTexture2D"

[deps]

source_file="res://tex/t{i}.png"

[params]

compress/high_quality=false
compress/hdr_compression=1
compress/normal_map=0
compress/channel_pack=0
roughness/mode=0
roughness/src_normal=""
streaming/min_lod_override=0
streaming/max_lod_override=0
"""
            )
    with open(os.path.join(out, "project.godot"), "w") as f:
        f.write(
            """config_version=5

[application]
config/name="texture streaming bench"

[rendering]
renderer/rendering_method="forward_plus"
textures/streaming/enabled=true
"""
        )
    here = os.path.dirname(os.path.abspath(__file__))
    for name in ("bench.gd", "bench_start.gd", "run_start.sh"):
        shutil.copy(os.path.join(here, name), os.path.join(out, name))


if __name__ == "__main__":
    main()
