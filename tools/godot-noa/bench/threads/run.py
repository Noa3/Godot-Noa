#!/usr/bin/env python3
"""Thread scaling benchmark: runs each scenario with 1, 2, 4, ... pool threads and prints a table.

  run.py --godot <binary> [--threads 1,2,4,8,16,32] [--scenarios a,b] [--repeat 3] [--out x.json] [--pin] [--physics3d "Jolt Physics"]

The pool size is set per run through a copy of the project (threading/worker_pool/max_threads).
--pin additionally limits the process to that many CPUs with taskset, so a run with 2 threads on a
32 core PC behaves like a 2 core PC (without it, other cores stay free for the OS and the main thread).
Numbers are best of --repeat runs. Everything is headless, so GPU work is not measured.
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))

# name: (n, frames, work)
SCENARIOS = {
    "pool_group_big": ("pool_group", 100000, 20, 100),
    "pool_group_light": ("pool_group", 100000, 20, 0),
    "pool_group_small": ("pool_group_small", 8, 2000, 20),
    "pool_group_tiny": ("pool_group_small", 2, 2000, 20),
    "pool_tasks": ("pool_tasks", 2000, 10, 20),
    "main_group": ("main_group", 64, 60, 200),
    "thread_groups": ("thread_groups", 64, 60, 200),
    "thread_groups_few": ("thread_groups", 4, 60, 200),
    "anim_main": ("anim_main", 200, 60, 40),
    "anim_threaded": ("anim_threaded", 200, 60, 40),
    "physics_3d_islands": ("physics_3d_islands", 1000, 120, 0),
    "physics_3d_pile": ("physics_3d_pile", 600, 120, 0),
    "physics_3d_stacks": ("physics_3d_stacks", 4000, 120, 0),
    "physics_3d_pile_big": ("physics_3d_pile", 3000, 120, 0),
    "physics_2d_islands": ("physics_2d_islands", 2000, 120, 0),
}


def prepare(threads, physics3d=None, group_tasks=None, wake_us=None, settings=()):
    d = tempfile.mkdtemp(prefix="thrbench_")
    for f in os.listdir(HERE):
        if f.endswith((".gd", ".tscn", ".godot")):
            shutil.copy(os.path.join(HERE, f), d)
    p = os.path.join(d, "project.godot")
    s = open(p).read().replace("worker_pool/max_threads=-1", f"worker_pool/max_threads={threads}")
    if physics3d:
        s = s.replace('3d/physics_engine="GodotPhysics3D"', f'3d/physics_engine="{physics3d}"')
    if group_tasks is not None:
        s += f"worker_pool/max_group_tasks={group_tasks}\n"
    if wake_us is not None:
        s += f"worker_pool/group_wake_min_work_us={wake_us}\n"
    for item in settings:
        key, value = item.split("=", 1)
        s += f"{key.removeprefix('threading/worker_pool/')}={value}\n"
    open(p, "w").write(s)
    return d


def run_one(godot, label, threads, pin, extra, physics3d=None, group_tasks=None, wake_us=None, settings=()):
    scen, n, frames, work = SCENARIOS[label]
    d = prepare(threads, physics3d, group_tasks, wake_us, settings)
    try:
        cmd = [
            os.path.abspath(godot),
            "--headless",
            "--fixed-fps",
            "60",
            "--path",
            d,
            *extra,
            "--",
            f"scenario={scen}",
            f"n={n}",
            f"frames={frames}",
            f"work={work}",
        ]
        if pin:
            cmd = ["taskset", "-c", f"0-{max(threads, 1) - 1}"] + cmd
        pr = subprocess.run(cmd, capture_output=True, text=True, timeout=900, cwd=d)
        for line in pr.stdout.splitlines():
            if line.startswith("RESULT "):
                return json.loads(line.split(" ", 2)[2])
        sys.stderr.write(f"[{label} x{threads}] no result\n{pr.stdout[-600:]}\n{pr.stderr[-600:]}\n")
    finally:
        shutil.rmtree(d, ignore_errors=True)
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--godot")
    ap.add_argument("--threads", default="1,2,4")
    ap.add_argument("--scenarios", default=",".join(SCENARIOS))
    ap.add_argument("--repeat", type=int, default=3)
    ap.add_argument("--pin", action="store_true")
    ap.add_argument("--out")
    ap.add_argument(
        "--physics3d",
        help='3D physics engine for the physics_3d_* scenarios, e.g. "Jolt Physics" (default GodotPhysics3D)',
    )
    ap.add_argument("--godot-arg", action="append", default=[])
    ap.add_argument(
        "--group-tasks", type=int, help="threading/worker_pool/max_group_tasks (0 = physical cores, the default)"
    )
    ap.add_argument(
        "--wake-us",
        type=int,
        help="threading/worker_pool/group_wake_min_work_us (0 = wake all workers at once, as before)",
    )
    ap.add_argument(
        "--setting",
        action="append",
        default=[],
        help="another threading/worker_pool/ setting, e.g. sync_group_inline_us=0 (repeatable)",
    )
    a = ap.parse_args()
    threads = [int(x) for x in a.threads.split(",")]
    results = {}
    for label in a.scenarios.split(","):
        results[label] = {}
        for t in threads:
            best = None
            for _ in range(a.repeat):
                r = run_one(a.godot, label, t, a.pin, a.godot_arg, a.physics3d, a.group_tasks, a.wake_us, a.setting)
                if r and (best is None or r["us_per_frame"] < best["us_per_frame"]):
                    best = r
            results[label][t] = best["us_per_frame"] if best else None
    print(f"{'scenario':22}" + "".join(f"{t:>12}" for t in threads) + "   speedup vs 1")
    for label, row in results.items():
        base = row.get(threads[0])
        cells = "".join(f"{(row[t] if row[t] is not None else float('nan')):12.0f}" for t in threads)
        sp = "  ".join(f"{base / row[t]:.2f}x" for t in threads if row[t] and base)
        print(f"{label:22}{cells}   {sp}")
    print("(microseconds per frame, or per call for pool_* scenarios; lower is better)")
    if a.out:
        json.dump(results, open(a.out, "w"), indent=1)


if __name__ == "__main__":
    main()
