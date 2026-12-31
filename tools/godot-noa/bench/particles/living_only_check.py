#!/usr/bin/env python3
"""Checks that drawing only the living particle slots gives the same picture as drawing all slots.

Renders the same fixed-seed frame of tests/particles_bench twice, with `--living=0` and `--living=1`, and compares
the two PNGs pixel by pixel. Also prints the frame time of both draws, so a GPU run shows the saving.

    living_only_check.py /path/to/godot [--xvfb] [--vulkan-icd lvp] [-- extra engine args]

Cloud: pass --xvfb and --vulkan-icd /usr/share/vulkan/icd.d/lvp_icd.json (software GPU, picture is meaningful, time is not).
"""

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

BENCH = Path(__file__).resolve().parents[4] / "tests" / "particles_bench"


def run(godot: str, living: int, shot: Path, args: argparse.Namespace) -> float:
    cmd = [godot, "--path", str(BENCH), "--fixed-fps", "60", "--rendering-driver", "vulkan", *args.engine, "--"]
    cmd += [
        "--case=dead",
        f"--amount={args.amount}",
        "--lifetime=2",
        f"--emit-for={args.emit_for}",
        "--seed=7",
        f"--living={living}",
        *args.bench_arg,
    ]
    cmd += [f"--shotframe={args.frame}", f"--shotfile={shot}"]
    if args.xvfb:
        cmd = ["xvfb-run", "-a", "-s", "-screen 0 1280x720x24", *cmd]
    env = dict(os.environ)
    if args.vulkan_icd:
        env["VK_ICD_FILENAMES"] = args.vulkan_icd
    subprocess.run(cmd, env=env, check=True, capture_output=True, text=True, timeout=600)
    # Second run for the time: no screenshot, a short measuring window.
    cmd2 = [godot, "--path", str(BENCH), "--rendering-driver", "vulkan", *args.engine, "--"]
    cmd2 += [
        "--case=dead",
        f"--amount={args.amount}",
        "--lifetime=2",
        f"--emit-for={args.emit_for}",
        "--seed=7",
        f"--living={living}",
        *args.bench_arg,
        "--warmup=3",
        "--seconds=3",
    ]
    if args.xvfb:
        cmd2 = ["xvfb-run", "-a", "-s", "-screen 0 1280x720x24", *cmd2]
    out = subprocess.run(cmd2, env=env, check=True, capture_output=True, text=True, timeout=600).stdout
    match = re.search(r"BENCH case=dead .*frame_ms=([0-9.]+)", out)
    return float(match.group(1)) if match else -1.0


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("godot")
    parser.add_argument("--xvfb", action="store_true")
    parser.add_argument("--vulkan-icd", default="")
    parser.add_argument("--amount", type=int, default=20000)
    parser.add_argument("--frame", type=int, default=90)
    parser.add_argument(
        "--emit-for", default="0.5", help="seconds the system emits; a large value keeps every slot alive"
    )
    parser.add_argument("--bench-arg", action="append", default=[], help="extra bench argument, for example --taa")
    parser.add_argument("engine", nargs="*", help="extra engine arguments, for example --gpu-index 1")
    args = parser.parse_args()

    from PIL import Image, ImageChops  # Imported late: only this check needs it.

    out_dir = Path("/tmp/living_only_check")
    out_dir.mkdir(exist_ok=True)
    times = {}
    for living in (0, 1):
        times[living] = run(args.godot, living, out_dir / f"living{living}.png", args)

    a = Image.open(out_dir / "living0.png").convert("RGB")
    b = Image.open(out_dir / "living1.png").convert("RGB")
    diff = ImageChops.difference(a, b)
    box = diff.getbbox()
    differing = sum(1 for px in diff.getdata() if px != (0, 0, 0)) if box else 0
    print(f"frame_ms: all slots {times[0]}, living only {times[1]}")
    print(f"picture: {differing} of {a.width * a.height} pixels differ")
    return 0 if differing == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
