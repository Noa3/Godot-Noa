#!/usr/bin/env python3
"""Runs the physics/render thread benchmark in several configurations and prints a table.

Example (PC, real display):
    python3 run.py --godot /path/to/godot.linuxbsd.template_debug.x86_64 --seconds 10 --repeat 3

Example (no GPU, Xvfb + lavapipe): add --xvfb. The numbers are then only good for stability checks.

Every configuration is run in a copy of this folder, with its settings written into project.godot.
A run is "clean" when it printed no ERROR, WARNING or SCRIPT ERROR lines apart from the known ones.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))

# name -> {section/key: value}. Values are written as in project.godot.
CONFIGS = {
    "base": {},
    "interp": {"physics/common/physics_interpolation": "true"},
    "phys3d_thread": {"physics/3d/run_on_separate_thread": "true"},
    "phys2d_thread": {"physics/2d/run_on_separate_thread": "true"},
    "phys_threads": {"physics/3d/run_on_separate_thread": "true", "physics/2d/run_on_separate_thread": "true"},
    "render_thread": {"rendering/driver/threads/thread_model": "2"},
    "all": {
        "physics/common/physics_interpolation": "true",
        "physics/3d/run_on_separate_thread": "true",
        "physics/2d/run_on_separate_thread": "true",
        "rendering/driver/threads/thread_model": "2",
    },
}
ENGINES = {"godot": "GodotPhysics3D", "jolt": "Jolt Physics"}

# Lines that are not caused by the settings under test.
IGNORED = [
    r"separate rendering thread feature",
    r"Should you encounter such problems",
    r"lavapipe",
    r"WARNING: .*ALSA",
    r"ERROR: .*(audio|Audio)",
    r"Falling back to the dummy audio driver",
    r"^\s+at: ",
]


def write_project(dst, settings, engine):
    with open(os.path.join(HERE, "project.godot"), encoding="utf-8") as f:
        text = f.read()
    sections = {}
    allv = dict(settings)
    allv["physics/3d/physics_engine"] = f'"{ENGINES[engine]}"'
    for key, value in allv.items():
        section, name = key.split("/", 1)
        sections.setdefault(section, []).append((name, value))
    for section, items in sections.items():
        block = "".join(f"{n}={v}\n" for n, v in items)
        header = f"[{section}]\n"
        if header in text:
            text = text.replace(header, header + "\n" + block, 1)
        else:
            text += "\n" + header + "\n" + block
    shutil.copytree(
        HERE, dst, ignore=shutil.ignore_patterns("run.py", "*.md", "results*", "__pycache__"), dirs_exist_ok=True
    )
    with open(os.path.join(dst, "project.godot"), "w", encoding="utf-8") as f:
        f.write(text)


def run_one(args, name, engine):
    tmp = tempfile.mkdtemp(prefix="prt_")
    try:
        write_project(tmp, CONFIGS[name], engine)
        cmd = [
            os.path.abspath(args.godot),
            "--audio-driver",
            "Dummy",
            "--rendering-driver",
            args.driver,
            "--",
            f"--seconds={args.seconds}",
            f"--bodies={args.bodies}",
            f"--warmup={args.warmup}",
        ]
        if args.xvfb:
            cmd = ["xvfb-run", "-a"] + cmd
        env = dict(os.environ)
        if args.xvfb and os.path.exists("/usr/share/vulkan/icd.d/lvp_icd.json"):
            env["VK_ICD_FILENAMES"] = "/usr/share/vulkan/icd.d/lvp_icd.json"
        try:
            proc = subprocess.run(
                cmd, capture_output=True, text=True, timeout=args.seconds + args.warmup + args.timeout, env=env, cwd=tmp
            )
            out = proc.stdout + "\n" + proc.stderr
            code = proc.returncode
        except subprocess.TimeoutExpired as e:
            out = (e.stdout or b"").decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
            code = -999
        result = None
        issues = []
        for line in out.splitlines():
            if line.startswith("BENCH_RESULT "):
                result = json.loads(line[len("BENCH_RESULT ") :])
            elif re.search(r"(ERROR|WARNING|SCRIPT ERROR|Parse Error|Segmentation|crash)", line, re.I):
                if not any(re.search(p, line) for p in IGNORED):
                    issues.append(line.strip())
        return {"config": name, "engine": engine, "exit": code, "result": result, "issues": issues}
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--godot", required=True, help="Godot binary (editor or template, built from this fork)")
    ap.add_argument("--seconds", type=float, default=10.0)
    ap.add_argument("--warmup", type=float, default=2.0)
    ap.add_argument("--bodies", type=int, default=300)
    ap.add_argument("--repeat", type=int, default=1)
    ap.add_argument("--configs", default=",".join(CONFIGS), help="comma separated, default all: " + ",".join(CONFIGS))
    ap.add_argument("--engines", default="godot,jolt")
    ap.add_argument("--driver", default="vulkan")
    ap.add_argument("--xvfb", action="store_true")
    ap.add_argument("--timeout", type=float, default=60.0)
    ap.add_argument("--out", default="", help="write all results as JSON to this file")
    args = ap.parse_args()

    runs = []
    for engine in args.engines.split(","):
        for name in args.configs.split(","):
            for i in range(args.repeat):
                r = run_one(args, name, engine)
                runs.append(r)
                res = r["result"]
                if res:
                    print(
                        "%-6s %-14s fps %7.1f  frame avg/p99/max %6.2f/%6.2f/%7.2f ms  physics %5.2f ms  cv3d %6s frozen3d %6s  ray %d/%d  issues %d"
                        % (
                            engine,
                            name,
                            res["fps"],
                            res["frame_ms_avg"],
                            res["frame_ms_p99"],
                            res["frame_ms_max"],
                            res["physics_ms_avg"],
                            res["smooth_cv_3d"],
                            res["frozen_3d"],
                            res["ray_ok"],
                            res["ray_ok"] + res["ray_fail"],
                            len(r["issues"]),
                        )
                    )
                else:
                    print(
                        "%-6s %-14s NO RESULT (exit %s), %d issue lines" % (engine, name, r["exit"], len(r["issues"]))
                    )
                for line in r["issues"][:5]:
                    print("    " + line)
                sys.stdout.flush()
    if args.out:
        with open(args.out, "w", encoding="utf-8") as f:
            json.dump(runs, f, indent=1)

    # Checks that decide whether a setting is safe to be a default.
    print("\nChecks")
    bad = 0
    for engine in args.engines.split(","):
        base = [r for r in runs if r["engine"] == engine and r["config"] == "base" and r["result"]]
        for r in runs:
            if r["engine"] != engine or r["config"] == "base":
                continue
            res = r["result"]
            if not res:
                print("FAIL {}/{}: no result".format(engine, r["config"]))
                bad += 1
                continue
            if r["issues"]:
                print("FAIL %s/%s: %d error/warning lines" % (engine, r["config"], len(r["issues"])))
                bad += 1
            if res["ray_fail"] or res["ray2d_fail"]:
                print(
                    "FAIL %s/%s: space query failed %d/%d times"
                    % (engine, r["config"], res["ray_fail"], res["ray2d_fail"])
                )
                bad += 1
            if base and base[0]["result"]["hash_3d"] != res["hash_3d"]:
                print(
                    "NOTE {}/{}: 3D body positions after 180 physics frames differ from base (threads should not change them, but a different timing can)".format(
                        engine, r["config"]
                    )
                )
    print("%d failing checks" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
