#!/usr/bin/env python3
"""Count heap allocations per frame in steady state, per scenario and per allocating function.

  audit_allocs.py --godot <binary> [--scenarios a,b] [--nodes 1000]

Runs each scenario under valgrind (callgrind) for 10 and for 40 frames and subtracts the two, so
start-up and scene setup cancel out. A frame of a quiet scene should allocate (almost) nothing; a
count that grows with the node count points at per-node-per-frame allocations. Needs valgrind.
"""

import argparse
import collections
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT = "process_script,transform_2d,sprites_2d,meshes_3d,physics_2d,physics_3d,signals_groups,animation_players,tweens_timers,areas_rays"


def parse(path):
    names = {}
    cur = None
    cfn = None
    calls = collections.Counter()
    with open(path) as f:
        for line in f:
            m = re.match(r"^(fn|cfn)=\((\d+)\)(?: (.*))?$", line.rstrip("\n"))
            if m:
                kind, ident, name = m.groups()
                if name:
                    names[ident] = name
                if kind == "fn":
                    cur = ident
                else:
                    cfn = ident
            elif line.startswith("calls="):
                calls[(cur, cfn)] += int(line.split()[0].split("=")[1])
    return names, calls


def allocs(path):
    names, calls = parse(path)
    total = collections.Counter()
    for (caller, callee), count in calls.items():
        if "alloc_static" in names.get(callee, ""):
            total[names.get(caller, caller)[:110]] += count
    return total


def profile(godot, scenario, nodes, frames, out):
    cmd = [
        "valgrind",
        "--tool=callgrind",
        f"--callgrind-out-file={out}",
        os.path.abspath(godot),
        "--headless",
        "--fixed-fps",
        "60",
        "--",
        f"scenario={scenario}",
        f"n={nodes}",
        f"frames={frames}",
        "warmup=5",
    ]
    subprocess.run(cmd, cwd=HERE, capture_output=True, timeout=1800)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--godot", required=True)
    ap.add_argument("--scenarios", default=DEFAULT)
    ap.add_argument("--nodes", type=int, default=1000)
    ap.add_argument("--top", type=int, default=3)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        for scenario in a.scenarios.split(","):
            short, long_ = os.path.join(tmp, "s.out"), os.path.join(tmp, "l.out")
            profile(a.godot, scenario, a.nodes, 10, short)
            profile(a.godot, scenario, a.nodes, 40, long_)
            lo, hi = allocs(short), allocs(long_)
            diff = collections.Counter({k: (hi[k] - lo.get(k, 0)) / 30.0 for k in hi})
            diff = collections.Counter({k: v for k, v in diff.items() if v >= 0.5})
            print(f"{scenario:20} {sum(diff.values()):9.1f} allocations per frame")
            for name, count in diff.most_common(a.top):
                print(f"{'':22}{count:9.1f}  {name}")
            sys.stdout.flush()


if __name__ == "__main__":
    main()
