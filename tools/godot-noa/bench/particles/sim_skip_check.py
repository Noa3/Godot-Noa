#!/usr/bin/env python3
"""Checks that two engine builds draw the same particle pictures (used for the dead-slot skip in the simulation).

Renders fixed-seed frames of tests/particles_bench with both builds and compares every pixel.

    sim_skip_check.py /path/to/godot_before /path/to/godot_after [--xvfb] [--vulkan-icd /usr/share/vulkan/icd.d/lvp_icd.json]
"""

import argparse
import os
import subprocess
import sys
from pathlib import Path

BENCH = Path(__file__).resolve().parents[4] / "tests" / "particles_bench"

CASES = [
    ("dead", ["--case=dead", "--amount=20000", "--lifetime=2", "--emit-for=0.5", "--seed=7"], [30, 60, 100, 150]),
    ("dead-small", ["--case=dead", "--amount=2000", "--lifetime=2", "--emit-for=0.5", "--seed=7"], [30, 100]),
    ("ratio", ["--case=ratio", "--amount=20000", "--ratio=0.3", "--seed=7"], [60, 150]),
    ("far", ["--case=far", "--systems=40", "--amount=2000"], [90]),
]


def shot(godot: str, args: list[str], frame: int, out: Path, opts: argparse.Namespace) -> None:
    cmd = [
        godot,
        "--path",
        str(BENCH),
        "--fixed-fps",
        "60",
        "--rendering-driver",
        "vulkan",
        "--",
        *args,
        f"--shotframe={frame}",
        f"--shotfile={out}",
    ]
    if opts.xvfb:
        cmd = ["xvfb-run", "-a", "-s", "-screen 0 1280x720x24", *cmd]
    env = dict(os.environ)
    if opts.vulkan_icd:
        env["VK_ICD_FILENAMES"] = opts.vulkan_icd
    subprocess.run(cmd, env=env, check=True, capture_output=True, timeout=600)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("before")
    parser.add_argument("after")
    parser.add_argument("--xvfb", action="store_true")
    parser.add_argument("--vulkan-icd", default="")
    opts = parser.parse_args()

    from PIL import Image, ImageChops  # Imported late: only this check needs it.

    out_dir = Path("/tmp/sim_skip_check")
    out_dir.mkdir(exist_ok=True)
    total = 0
    for name, args, frames in CASES:
        for frame in frames:
            a = out_dir / f"{name}_{frame}_before.png"
            b = out_dir / f"{name}_{frame}_after.png"
            shot(opts.before, args, frame, a, opts)
            shot(opts.after, args, frame, b, opts)
            diff = ImageChops.difference(Image.open(a).convert("RGB"), Image.open(b).convert("RGB"))
            differing = sum(1 for px in diff.getdata() if px != (0, 0, 0)) if diff.getbbox() else 0
            print(f"{name} frame {frame}: {differing} pixels differ")
            total += differing
    print("TOTAL differing pixels:", total)
    return 0 if total == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
