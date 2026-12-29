#!/usr/bin/env python3
# ruff: noqa: UP031
"""Measure how long a big scene takes to load: serial loader against the parallel (sub-threads) loader,
warm and cold file cache, with the time split by resource type.

  run.py --godot bin/godot.linuxbsd.editor.x86_64 --out /tmp/sceneload [--scale 1.0] [--runs 5]
         [--renderer headless|window] [--cold-only] [--project existing_generated_project]
         [--scripts-in-sequence]

What it does:
  1. Generates the test project (make_project.py) and imports it with the editor (--headless --import),
     then switches every second texture to VRAM compression and imports again. Skipped when the
     project already exists and was imported.
  2. Whole scene, one process per measurement, serial and parallel alternating, the best and the median
     of --runs, warm file cache and cold file cache (posix_fadvise DONTNEED on every project file; no
     root needed. It drops what the OS can drop; a drive with its own cache is not flushed).
  3. Per resource type (textures, meshes, scripts, materials, scenes): raw file read, load serial,
     load parallel. read = disk + cache only, load - read = decode/compile/construct.

GPU upload: with --renderer headless (the default, and the only choice in the cloud) there is no GPU, so
"instantiate" and "two frames" do not contain texture or buffer uploads. On a PC use --renderer window;
the editor build then runs the test with the real renderer, and those two columns include the uploads
and the first draw.
The result goes to <out>/result.json and the table to the terminal. Times are milliseconds.
"""

import argparse
import json
import os
import re
import statistics
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
GROUPS = ["textures", "meshes", "scripts", "materials", "scenes"]


def sh(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def engine(args, proj, extra, timeout=900):
    cmd = [args.godot, "--path", proj]
    if args.renderer == "headless":
        cmd.append("--headless")
    cmd += extra
    return sh(cmd, timeout=timeout)


def prepare(args, proj):
    marker = os.path.join(proj, ".scene_load_ready")
    if os.path.exists(marker):
        return
    if not os.path.exists(os.path.join(proj, "project.godot")):
        r = sh([sys.executable, os.path.join(HERE, "make_project.py"), proj, "--scale", str(args.scale)])
        print(r.stdout.strip(), r.stderr.strip())
    print("importing ...", flush=True)
    r = engine(args, proj, ["--headless", "--import"] if args.renderer != "headless" else ["--import"])
    if "ERROR" in r.stdout + r.stderr:
        print((r.stdout + r.stderr)[-2000:])
    # Every second texture: VRAM compressed instead of lossless.
    n = 0
    for f in sorted(os.listdir(os.path.join(proj, "textures"))):
        if f.endswith(".png.import"):
            i = int(re.search(r"t(\d+)", f).group(1))
            if i % 2 == 1:
                p = os.path.join(proj, "textures", f)
                s = open(p).read()
                s = s.replace("compress/mode=0", "compress/mode=2")
                open(p, "w").write(s)
                n += 1
    print("importing again (%d textures VRAM compressed) ..." % n, flush=True)
    r = engine(args, proj, ["--headless", "--import"] if args.renderer != "headless" else ["--import"])
    open(marker, "w").write("ok\n")


def drop_cache(proj):
    n = 0
    for root, _, files in os.walk(proj):
        for f in files:
            try:
                fd = os.open(os.path.join(root, f), os.O_RDONLY)
                os.posix_fadvise(fd, 0, 0, os.POSIX_FADV_DONTNEED)
                os.close(fd)
                n += 1
            except OSError:
                pass
    return n


def one(args, proj, params, cold):
    if cold:
        drop_cache(proj)
    extra = ["--script", os.path.join(HERE, "measure.gd"), "--"] + params
    r = engine(args, proj, extra)
    for line in (r.stdout + r.stderr).splitlines():
        if line.startswith("SCENELOAD "):
            return json.loads(line[len("SCENELOAD ") :])
    print("no result:", (r.stdout + r.stderr)[-1500:])
    return None


def med(vals):
    vals = [v for v in vals if v is not None]
    return statistics.median(vals) if vals else float("nan")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--godot", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--scale", type=float, default=1.0)
    ap.add_argument("--runs", type=int, default=5)
    ap.add_argument("--renderer", choices=["headless", "window"], default="headless")
    ap.add_argument("--cold-only", action="store_true")
    ap.add_argument("--project", help="use this already generated project instead of OUT/project")
    ap.add_argument(
        "--scripts-in-sequence",
        action="store_true",
        help="turn on application/run/scripts_in_sequence_when_parallel for the parallel columns",
    )
    args = ap.parse_args()
    if args.scripts_in_sequence:
        os.environ["SCENELOAD_SCRIPTS_IN_SEQUENCE"] = "1"
    args.godot = os.path.abspath(args.godot)
    os.makedirs(args.out, exist_ok=True)
    proj = os.path.abspath(args.project or os.path.join(args.out, "project"))
    prepare(args, proj)

    res = {"scene": {}, "groups": {}}
    temps = [True] if args.cold_only else [False, True]
    for cold in temps:
        key = "cold" if cold else "warm"
        if not cold:
            one(args, proj, ["mode=serial"], False)  # fill the file cache
        runs = {"serial": [], "parallel": [], "change_serial": [], "change_parallel": []}
        for i in range(args.runs):
            order = ["serial", "parallel", "change_serial", "change_parallel"]
            if i % 2:
                order.reverse()
            for m in order:
                runs[m].append(one(args, proj, ["mode=" + m], cold))
        res["scene"][key] = runs
        print("\nWhole scene, %s file cache, %d runs each (median [best]):" % (key, args.runs))
        for col in ["load_ms", "instantiate_ms", "add_child_ms", "two_frames_ms", "total_ms"]:
            cells = []
            for m in ["serial", "parallel", "change_serial", "change_parallel"]:
                vals = [r[col] for r in runs[m] if r and col in r]
                cells.append(
                    "{} {:7.1f} [{:7.1f}]".format(
                        m.replace("change_", "chg_")[:8], med(vals), min(vals) if vals else float("nan")
                    )
                )
            print("  %-15s %s" % (col, "  ".join(cells)))
        for a, b in [("serial", "parallel"), ("change_serial", "change_parallel")]:
            s = med([r["total_ms"] for r in runs[a] if r])
            p = med([r["total_ms"] for r in runs[b] if r])
            if s == s and p == p and p > 0:
                print(f"  total: {b} is {s / p:.2f}x the speed of {a}")

    print("\nBy resource type (median ms, %d runs):" % max(1, args.runs // 2))
    print("  %-10s %-5s %10s %10s %10s %10s" % ("group", "temp", "read", "serial", "parallel", "MB read"))
    for g in GROUPS:
        for cold in temps:
            key = "cold" if cold else "warm"
            reps = max(1, args.runs // 2)
            rd, se, pa, by = [], [], [], []
            if not cold:
                one(args, proj, ["mode=group_serial", "group=" + g], False)
            for _ in range(reps):
                r = one(args, proj, ["mode=read", "group=" + g], cold)
                if r:
                    rd.append(r["load_ms"])
                    by.append(r["bytes"])
                r = one(args, proj, ["mode=group_serial", "group=" + g], cold)
                se.append(r["load_ms"] if r else None)
                r = one(args, proj, ["mode=group_parallel", "group=" + g], cold)
                pa.append(r["load_ms"] if r else None)
            res["groups"].setdefault(g, {})[key] = {
                "read": rd,
                "serial": se,
                "parallel": pa,
                "bytes": by[0] if by else 0,
            }
            print(
                "  %-10s %-5s %10.1f %10.1f %10.1f %10.1f"
                % (g, key, med(rd), med(se), med(pa), (by[0] if by else 0) / 1e6)
            )
    with open(os.path.join(args.out, "result.json"), "w") as f:
        json.dump(res, f, indent=1)
    print("\nresult:", os.path.join(args.out, "result.json"))


if __name__ == "__main__":
    main()
