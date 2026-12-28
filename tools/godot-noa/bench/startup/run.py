#!/usr/bin/env python3
# ruff: noqa: UP031
"""Measure how long the editor or a game takes to start, from the process spawn to idle.

The engine records the timeline itself (--startup-timeline, see docs/godot-noa/STARTUP_TIMELINE.md).
This script starts it N times, adds the time before the engine's own clock started, and prints
the median of every milestone and the biggest counters.

  run.py --godot bin/godot.linuxbsd.editor.x86_64 --project /path/to/project --mode editor --runs 5
  run.py --godot game.x86_64 --mode game --runs 5 -- --main-pack game.pck
  run.py ... --cold     # every run gets a fresh HOME (editor settings, shader cache) and, for the
                        # editor, the project's .godot import cache is removed first
  run.py ... --xvfb     # run under xvfb-run when there is no display

Milestones are given in milliseconds since the process was spawned ("click").
"""

import argparse
import json
import os
import shutil
import statistics
import subprocess
import sys
import tempfile
import time

MILESTONES = [
    "process_main_begin",
    "Startup: Main::Setup",
    "Servers: Display",
    "Servers: Rendering",
    "boot_splash_shown",
    "Startup: Main::Setup2",
    "editor_node_constructing",
    "first_frame_drawn",
    "start_done",
    "editor_first_scan_done",
    "editor_scene_opened",
    "idle",
]


def run_once(args, run_index, extra):
    home = None
    env = dict(os.environ)
    if args.cold:
        home = tempfile.mkdtemp(prefix="startup_home_")
        env["HOME"] = home
        env["XDG_DATA_HOME"] = os.path.join(home, ".local/share")
        env["XDG_CONFIG_HOME"] = os.path.join(home, ".config")
        env["XDG_CACHE_HOME"] = os.path.join(home, ".cache")
        if args.mode == "editor" and args.project:
            shutil.rmtree(os.path.join(args.project, ".godot"), ignore_errors=True)
    elif args.home:
        env["HOME"] = args.home
        env["XDG_DATA_HOME"] = os.path.join(args.home, ".local/share")
        env["XDG_CONFIG_HOME"] = os.path.join(args.home, ".config")
        env["XDG_CACHE_HOME"] = os.path.join(args.home, ".cache")

    out = os.path.join(args.out_dir, "timeline_%d.json" % run_index)
    if os.path.exists(out):
        os.remove(out)
    env["GODOT_NOA_STARTUP_TIMELINE"] = out
    env["GODOT_NOA_STARTUP_TIMELINE_QUIT"] = "1"

    cmd = [args.godot]
    if args.mode == "editor":
        cmd.append("-e")
    if args.project:
        cmd += ["--path", args.project]
    cmd += extra
    if args.xvfb and not os.environ.get("DISPLAY"):
        cmd = ["xvfb-run", "-a", "-s", "-screen 0 1280x720x24"] + cmd

    spawn_epoch = time.time()
    t0 = time.monotonic()
    proc = subprocess.Popen(
        cmd,
        env=env,
        stdout=subprocess.DEVNULL if not args.verbose else None,
        stderr=subprocess.STDOUT if not args.verbose else None,
    )
    try:
        proc.wait(timeout=args.timeout)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait()
    wall = time.monotonic() - t0
    if home:
        shutil.rmtree(home, ignore_errors=True)
    if not os.path.exists(out):
        print("run %d: no timeline written (exit code %s)" % (run_index, proc.returncode), file=sys.stderr)
        return None
    with open(out) as f:
        data = json.load(f)
    pre_main_ms = data["epoch_at_ticks0_usec"] / 1000.0 - spawn_epoch * 1000.0
    data["pre_main_ms"] = max(pre_main_ms, 0.0)
    data["wall_ms"] = wall * 1000.0
    return data


def milestones(data):
    """Milestone name -> ms since spawn. Spans report where they ended."""
    result = {}
    pre = data["pre_main_ms"]
    for e in data["events"]:
        name = e["name"]
        at = e["at_ms"] + e.get("duration_ms", 0.0)
        if name not in result:  # first occurrence
            result[name] = pre + at
    return result


def span_table(data):
    pre = data["pre_main_ms"]
    rows = []
    for e in data["events"]:
        if "duration_ms" in e:
            rows.append((pre + e["at_ms"], e["duration_ms"], e["name"]))
    rows.sort()
    return rows


def median(values):
    return statistics.median(values) if values else float("nan")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--godot", required=True)
    ap.add_argument("--project")
    ap.add_argument("--mode", choices=["editor", "game"], default="editor")
    ap.add_argument("--runs", type=int, default=3)
    ap.add_argument("--cold", action="store_true", help="fresh HOME for every run; editor: delete .godot first")
    ap.add_argument("--home", help="use this HOME for every run (keeps settings and shader cache between runs)")
    ap.add_argument("--xvfb", action="store_true")
    ap.add_argument("--timeout", type=float, default=300.0)
    ap.add_argument("--out-dir", default=None)
    ap.add_argument("--json", help="write the summary to this file")
    ap.add_argument("--verbose", action="store_true", help="show the program's output")
    ap.add_argument("--top", type=int, default=12)
    ap.add_argument(
        "--timeline",
        type=float,
        default=None,
        metavar="MIN_MS",
        help="also list every event and every span of at least MIN_MS of the last run in time order",
    )
    ap.add_argument("extra", nargs="*", help="after --: arguments for the program")
    args = ap.parse_args()
    extra = args.extra
    if args.out_dir is None:
        args.out_dir = tempfile.mkdtemp(prefix="startup_timeline_")
    os.makedirs(args.out_dir, exist_ok=True)

    runs = []
    for i in range(args.runs):
        d = run_once(args, i, extra)
        if d:
            runs.append(d)
    if not runs:
        sys.exit(1)

    names = []
    per_run = [milestones(d) for d in runs]
    for m in MILESTONES:
        if any(m in r for r in per_run):
            names.append(m)
    for r in per_run:
        for n in r:
            if n not in names and not n[0].isupper():  # custom marks (Engine.mark_startup_event)
                names.append(n)

    summary = {
        "runs": len(runs),
        "mode": args.mode,
        "cold": args.cold,
        "milestones_ms": {},
        "pre_main_ms": median([d["pre_main_ms"] for d in runs]),
    }
    print(
        "%d run(s), mode=%s, %s"
        % (len(runs), args.mode, "cold" if args.cold else "warm (after the first run)" if args.runs > 1 else "as is")
    )
    print("%-32s %10s %10s %10s" % ("milestone (ms since spawn)", "median", "min", "max"))
    print("%-32s %10.1f" % ("(before the engine clock)", summary["pre_main_ms"]))
    for n in names:
        vals = [r[n] for r in per_run if n in r]
        summary["milestones_ms"][n] = median(vals)
        print("%-32s %10.1f %10.1f %10.1f" % (n, median(vals), min(vals), max(vals)))

    # Counters of the median-idle run (the last one is the warmest).
    last = runs[-1]
    counters = last.get("counters", {})
    print("\nWhere the time went (last run, self time, all threads):")
    print("%-28s %8s %10s %10s %10s" % ("category", "count", "self ms", "total ms", "MiB"))
    rows = sorted(counters.items(), key=lambda kv: -kv[1]["self_ms"])[: args.top]
    for k, v in rows:
        print("%-28s %8d %10.1f %10.1f %10.2f" % (k, v["count"], v["self_ms"], v["total_ms"], v["bytes"] / 1048576.0))
    summary["counters"] = counters

    slow = last.get("slow_frames", [])
    print("\nSlow frames (>= %.0f ms) in the last run: %d" % (last.get("slow_frame_threshold_ms", 0), len(slow)))
    for at, dur, sim in sorted(slow, key=lambda x: -x[1])[:8]:
        print(
            f"  at {at:8.1f} ms (engine clock): {dur:7.1f} ms (scene/physics/scripts {sim:7.1f} ms, render+rest {dur - sim:7.1f} ms)"
        )
    summary["slow_frames"] = slow

    print("\nLongest spans (last run):")
    spans = sorted(span_table(last), key=lambda r: -r[1])[: args.top]
    for at, dur, name in spans:
        print("  %-40s %9.1f ms (ended %9.1f ms after spawn)" % (name, dur, at + dur))
    summary["spans"] = span_table(last)
    if args.timeline is not None:
        print("\nTimeline of the last run (ms since spawn; spans show start, duration, thread):")
        pre = last["pre_main_ms"]
        rows = []
        for e in last["events"]:
            if "duration_ms" in e:
                if e["duration_ms"] >= args.timeline:
                    rows.append((pre + e["at_ms"], "span  {:8.1f} ms  {}".format(e["duration_ms"], e["name"])))
            else:
                rows.append((pre + e["at_ms"], "event {}".format(e["name"])))
        for at, text in sorted(rows):
            print(f"{at:9.1f}  {text}")
    summary["notes"] = last.get("notes", {})

    if args.json:
        with open(args.json, "w") as f:
            json.dump(summary, f, indent=1)


if __name__ == "__main__":
    main()
