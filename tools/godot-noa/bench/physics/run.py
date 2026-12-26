#!/usr/bin/env python3
"""Runs the physics scenarios and prints a table.

    run.py <godot-binary> [--engines "Jolt Physics,GodotPhysics3D"] [--dims 3d,2d]
           [--scenarios stack,pile] [--setting physics/common/physics_ticks_per_second=120]

Every run is a fresh process with `--headless --fixed-fps <ticks>`, so the simulation does not wait for the clock.
The determinism scenario is started twice per engine and the hashes are compared.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCEN3 = ["stack", "heavy", "pyramid", "pile", "tunnel", "chain", "ghost", "roll", "many", "bigpile", "query", "vehicle", "determinism"]
SCEN2 = ["stack", "heavy", "pyramid", "pile", "tunnel", "chain", "hang", "ghost", "roll", "query", "determinism"]


def make_project(engine3d, engine2d, extra):
    d = tempfile.mkdtemp(prefix="physbench_")
    for f in os.listdir(HERE):
        if f.endswith((".gd", ".godot")):
            shutil.copy(os.path.join(HERE, f), d)
    text = open(os.path.join(d, "project.godot")).read()
    text = re.sub(r'3d/physics_engine="[^"]*"', '3d/physics_engine="%s"' % engine3d, text)
    if engine2d:
        text = text.replace("[physics]\n", '[physics]\n\n2d/physics_engine="%s"' % engine2d, 1)
    for item in extra:
        key, value = item.split("=", 1)
        section, name = key.split("/", 1)
        text += '\n[%s]\n\n%s=%s\n' % (section, name, value)
    open(os.path.join(d, "project.godot"), "w").write(text)
    return d


def run_one(godot, project, script, scenario, timeout, extra=()):
    env = dict(os.environ, XDG_DATA_HOME=project + "/xdg", XDG_CONFIG_HOME=project + "/xdg", XDG_CACHE_HOME=project + "/xdg")
    cmd = [godot, "--headless", "--fixed-fps", "60", "--path", project, "-s", script, "--", "scenario=" + scenario, *extra]
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, env=env)
    except subprocess.TimeoutExpired:
        return ["RESULT %s TIMEOUT" % scenario], ""
    lines = [l for l in p.stdout.splitlines() if l.startswith("RESULT ")]
    errors = [l for l in (p.stdout + p.stderr).splitlines() if "ERROR" in l or "SCRIPT ERROR" in l]
    return lines, "\n".join(errors[:5])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("godot")
    ap.add_argument("--engines", default="Jolt Physics,GodotPhysics3D")
    ap.add_argument("--dims", default="3d,2d")
    ap.add_argument("--scenarios", default="")
    ap.add_argument("--arg", action="append", default=[], help="extra script argument, e.g. endmass=5")
    ap.add_argument("--timeout", type=int, default=600)
    ap.add_argument("--setting", action="append", default=[], help="extra project setting section/name=value (value as in project.godot)")
    a = ap.parse_args()
    wanted = [s for s in a.scenarios.split(",") if s]
    for dim in a.dims.split(","):
        engines = a.engines.split(",") if dim == "3d" else ["GodotPhysics2D"]
        for engine in engines:
            project = make_project(engine if dim == "3d" else "Jolt Physics", None, a.setting)
            script = "bench%s.gd" % dim
            print("== %s: %s" % (dim, engine))
            for sc in (SCEN3 if dim == "3d" else SCEN2):
                if wanted and sc not in wanted:
                    continue
                lines, errors = run_one(a.godot, project, script, sc, a.timeout, a.arg)
                if sc == "determinism" and lines:
                    again, _ = run_one(a.godot, project, script, sc, a.timeout, a.arg)
                    same = again == lines
                    lines = [lines[0] + " same_in_second_process=%s" % same]
                for l in lines:
                    print(l)
                if not lines:
                    print("RESULT %s NO OUTPUT" % sc)
                if errors:
                    print("   ", errors.replace("\n", "\n    "))
            shutil.rmtree(project, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
