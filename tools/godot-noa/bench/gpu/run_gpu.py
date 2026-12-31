#!/usr/bin/env python3
"""One command GPU benchmark: video memory, frame times, draw calls and warm-up hitches.

  run_gpu.py --godot <binary> [--out gpu.json] [--driver vulkan] [--scenarios a,b] [--quick]
  run_gpu.py --compare before.json after.json

Opens a window per scenario (about 10 s each) on the default GPU. Close other GPU programs first.
Use an editor build or a template build compiled with disable_path_overrides=no.
"""

import argparse
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

# name: n
FULL = {
    "sprites_2d": 20000,
    "sprites_2d_moving": 20000,
    "sprites_2d_churn": 20000,
    "textures_uncompressed": 24,
    "textures_bptc": 24,
    "meshes_3d": 5000,
    "meshes_3d_moving": 5000,
    "meshes_3d_materials": 500,
    "multimesh_3d": 100000,
    "shadows_3d": 2000,
}


def run_one(godot, name, n, driver, quick):
    frames = 100 if quick else 300
    cmd = [
        os.path.abspath(godot),
        "--path",
        HERE,
        "--rendering-driver",
        driver,
        "--resolution",
        "1280x720",
        "--",
        f"scenario={name}",
        f"n={n}",
        f"frames={frames}",
    ]
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    for line in p.stdout.splitlines():
        if line.startswith("RESULT "):
            return json.loads(line.split(" ", 2)[2])
    sys.stderr.write(f"[{name}] no result\n{p.stdout[-600:]}\n{p.stderr[-600:]}\n")
    return None


def compare(a, b):
    ra, rb = json.load(open(a)), json.load(open(b))
    print(f"{'scenario':24} {'metric':20} {'before':>10} {'after':>10} {'change':>8}")
    for name in rb:
        if name not in ra:
            continue
        for k, v in rb[name].items():
            if k in ("n", "gpu", "driver") or not isinstance(v, (int, float)):
                continue
            o = ra[name].get(k)
            if not o:
                continue
            print(f"{name:24} {k:20} {o:10.3f} {v:10.3f} {100.0 * (v - o) / o:+7.1f}%")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--godot")
    ap.add_argument("--out")
    ap.add_argument("--driver", default="vulkan")
    ap.add_argument("--scenarios")
    ap.add_argument("--quick", action="store_true")
    ap.add_argument("--compare", nargs=2)
    a = ap.parse_args()
    if a.compare:
        compare(*a.compare)
        return
    names = a.scenarios.split(",") if a.scenarios else list(FULL)
    results = {}
    for name in names:
        n = FULL[name] // (5 if a.quick and FULL[name] > 100 else 1)
        r = run_one(a.godot, name, n, a.driver, a.quick)
        if r:
            results[name] = r
            print(name, json.dumps(r), flush=True)
    if a.out:
        json.dump(results, open(a.out, "w"), indent=1)


if __name__ == "__main__":
    main()
