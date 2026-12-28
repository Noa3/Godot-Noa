#!/usr/bin/env python3
"""Run the runtime benchmarks with a Godot binary and print/save the results.

  run.py --godot <binary> [--out result.json] [--quick] [--scenarios a,b]
  run.py --compare before.json after.json

The binary can be an editor build or a template build compiled with disable_path_overrides=no
(the script starts it inside the project folder).
Everything runs headless with a fixed time step, so numbers show CPU cost of the engine and
scripts, not the GPU. GPU and video memory need a windowed run (see README.md).
"""

import argparse
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

# name: (n, frames)
FULL = {
    "process_script": (20000, 300),
    "process_empty": (20000, 300),
    "transform_2d": (20000, 300),
    "sprites_2d": (20000, 300),
    "meshes_3d": (10000, 300),
    "physics_2d": (2000, 300),
    "physics_3d": (1000, 300),
    "instantiate": (500, 1),
    "churn": (20000, 200),
    "teardown": (20000, 1),
    "teardown_grouped": (20000, 1),
    "signals_groups": (5000, 300),
    "animation_players": (2000, 300),
    "tweens_timers": (2000, 300),
    "areas_rays": (1000, 300),
    "areas_rays_3d": (1000, 300),
    "ui_containers": (4000, 300),
    "load_scene": (20000, 1),
    "load_scripts": (100, 1),
}
QUICK = {k: (max(1, v[0] // 10), max(1, v[1] // 3) if v[1] > 1 else 1) for k, v in FULL.items()}


def run_one(godot, name, n, frames, extra, project=HERE):
    cmd = [
        os.path.abspath(godot),
        "--headless",
        "--fixed-fps",
        "60",
        *extra,
        "--",
        f"scenario={name}",
        f"n={n}",
        f"frames={frames}",
    ]
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=600, cwd=project)
    for line in p.stdout.splitlines():
        if line.startswith("RESULT "):
            _, scen, js = line.split(" ", 2)
            return json.loads(js)
    sys.stderr.write(f"[{name}] no result\n{p.stdout[-800:]}\n{p.stderr[-800:]}\n")
    return None


def compare(a, b):
    ra, rb = json.load(open(a)), json.load(open(b))
    print(f"{'scenario':16} {'metric':26} {'before':>10} {'after':>10} {'change':>8}")
    for name in rb:
        if name not in ra:
            continue
        for k, v in rb[name].items():
            if k in ("n", "nodes", "objects", "resources") or not isinstance(v, (int, float)):
                continue
            o = ra[name].get(k)
            if o is None or o == 0:
                continue
            print(f"{name:16} {k:26} {o:10.3f} {v:10.3f} {100.0 * (v - o) / o:+7.1f}%")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--godot")
    ap.add_argument("--out")
    ap.add_argument("--quick", action="store_true")
    ap.add_argument("--scenarios")
    ap.add_argument("--repeat", type=int, default=3, help="runs per scenario; the best (lowest wall time) is kept")
    ap.add_argument("--compare", nargs=2)
    ap.add_argument("--project", default=HERE, help="copy of this project folder to run (for changed project settings)")
    ap.add_argument(
        "--godot-arg", action="append", default=[], help="extra engine argument, e.g. --physics-engine=Jolt"
    )
    a = ap.parse_args()
    if a.compare:
        compare(*a.compare)
        return
    table = QUICK if a.quick else FULL
    names = a.scenarios.split(",") if a.scenarios else list(table)
    results = {}
    for name in names:
        n, frames = table[name]
        best = None
        for _ in range(a.repeat):
            r = run_one(a.godot, name, n, frames, a.godot_arg, a.project)
            if r and (
                best is None
                or r["wall_ms_per_frame"] + r.get("instantiate_us_each", 0)
                < best["wall_ms_per_frame"] + best.get("instantiate_us_each", 0)
            ):
                best = r
        if best:
            results[name] = best
            print(name, json.dumps(best), flush=True)
    if a.out:
        json.dump(results, open(a.out, "w"), indent=1)


if __name__ == "__main__":
    main()
