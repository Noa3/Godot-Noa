#!/usr/bin/env python3
# ruff: noqa: UP031
"""Export test for the load order file (`godot_noa/load_order_file`) and `--record-load-order`.

  run.py --godot bin/godot.linuxbsd.editor.x86_64 [--work /tmp/load_order_export] [--scale 0.3]

Uses the generated scene loading project (tools/godot-noa/bench/scene_load). Steps, each a check:
  1. record the load order of a game run,
  2. export the pack without the option (A), with it (B, twice), with it and Compress Files (C),
  3. A and B hold the same files with the same checksums; B twice is byte-identical; B and C start the
     recorded files in the recorded order; A does not;
  4. the packs start (the game loads its main scene from them).
Prints RESULT: PASS or FAIL. Needs no export template (only the pack is written).
"""

import argparse
import hashlib
import importlib.util
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
BENCH = os.path.join(HERE, "..", "..", "bench", "scene_load")


def load_module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def sh(cmd, timeout=900):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)


def md5(path):
    return hashlib.md5(open(path, "rb").read()).hexdigest()


def preset(order_file, compress):
    return f"""[preset.0]

name="Test"
platform="Linux"
runnable=true
advanced_options=false
dedicated_server=false
custom_features=""
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path=""
patches=PackedStringArray()
encryption_include_filters=""
encryption_exclude_filters=""
seed=0
encrypt_pck=false
encrypt_directory=false
script_export_mode=2

[preset.0.options]

godot_noa/compress_files={"true" if compress else "false"}
godot_noa/load_order_file="{order_file}"
"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--godot", required=True)
    ap.add_argument("--work", default="/tmp/load_order_export")
    ap.add_argument("--scale", type=float, default=0.3)
    args = ap.parse_args()
    args.godot = os.path.abspath(args.godot)
    args.renderer = "headless"
    os.makedirs(args.work, exist_ok=True)
    fails = 0

    def check(name, ok, detail=""):
        nonlocal fails
        print(("PASS  " if ok else "FAIL  ") + name + ("  " + detail if detail else ""))
        if not ok:
            fails += 1

    run = load_module("sl_run", os.path.join(BENCH, "run.py"))
    loc = load_module("pck_locality", os.path.join(BENCH, "pck_locality.py"))
    proj = os.path.join(args.work, "project")
    if not os.path.exists(os.path.join(proj, "project.godot")):
        sh([sys.executable, os.path.join(BENCH, "make_project.py"), proj, "--scale", str(args.scale)])
    run.prepare(args, proj)

    order = os.path.join(args.work, "load_order.txt")
    if os.path.exists(order):
        os.remove(order)
    r = sh([args.godot, "--headless", "--path", proj, "--quit-after", "3", "--record-load-order", order])
    lines = [ln for ln in open(order).read().split("\n") if ln] if os.path.exists(order) else []
    check(
        "record-load-order writes the order",
        len(lines) > 20 and lines[0].startswith("res://") and len(set(lines)) == len(lines),
        "%d paths, first: %s" % (len(lines), lines[:1]),
    )
    check("the main scene comes first", lines[:1] == ["res://main.tscn"], str(lines[:2]))

    packs = {}
    for name, order_file, compress in [
        ("A", "", False),
        ("B", order, False),
        ("B2", order, False),
        ("C", order, True),
        ("A2", "", False),
    ]:
        open(os.path.join(proj, "export_presets.cfg"), "w").write(preset(order_file, compress))
        out = os.path.join(args.work, name + ".pck")
        if os.path.exists(out):
            os.remove(out)
        r = sh([args.godot, "--headless", "--path", proj, "--export-pack", "Test", out])
        ok = os.path.exists(out) and os.path.getsize(out) > 0
        check(f"export pack {name}", ok, "" if ok else (r.stdout + r.stderr)[-600:])
        packs[name] = out
    if fails:
        print("RESULT: FAIL (%d)" % fails)
        sys.exit(1)

    A = loc.read_directory(packs["A"])
    B = loc.read_directory(packs["B"])
    check("A and B hold the same files", set(A) == set(B), "%d / %d" % (len(A), len(B)))
    check("same checksums for every file", all(A[k][3] == B[k][3] for k in A if k in B))
    check("B twice is byte-identical", md5(packs["B"]) == md5(packs["B2"]))
    check("without the option the pack is the same as before (A twice)", md5(packs["A"]) == md5(packs["A2"]))

    for name in ["A", "B", "C"]:
        print(
            "INFO  locality {}: {}".format(
                name,
                subprocess.run(
                    [sys.executable, os.path.join(BENCH, "pck_locality.py"), packs[name], order, "--project", proj],
                    capture_output=True,
                    text=True,
                ).stdout.strip(),
            )
        )

    def jumps(name):
        return loc.walk(loc.read_directory(packs[name]), lines, proj)[1]

    ja, jb, jc = jumps("A"), jumps("B"), jumps("C")
    check("B reads (nearly) in file order", jb <= max(2, ja // 20), "jumps A=%d B=%d C=%d" % (ja, jb, jc))
    check("C (with Compress Files) keeps the order too", jc <= max(2, ja // 20))

    for name in ["A", "B", "C"]:
        r = sh([args.godot, "--headless", "--main-pack", packs[name], "--quit-after", "3"])
        text = r.stdout + r.stderr
        # The headless renderer prints unrelated material errors; only loading failures count.
        bad = [ln for ln in text.split("\n") if "Failed loading" in ln or "Parse Error" in ln or "not found" in ln]
        check(f"pack {name} starts and loads its main scene", r.returncode == 0 and not bad, "\n".join(bad[:3]))

    print("RESULT: ", "PASS" if fails == 0 else "FAIL (%d)" % fails)
    sys.exit(0 if fails == 0 else 1)


if __name__ == "__main__":
    main()
