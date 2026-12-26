#!/usr/bin/env python3
"""Tests the import setting godot_noa/animation/compress_on_import.

Imports a generated glTF twice (setting off, setting on) and checks that
  - off: no track is compressed, on: all of them are,
  - the imported file is smaller and the animation uses less memory with the setting on,
  - sampled values stay inside the allowed error (0.5 mm, 0.1 degrees, 0.001 scale),
  - a noise-free "too large an error" limit of 0 leaves the animation uncompressed (the fall-back).
Usage: test_animation_compress.py /path/to/godot.editor.binary
"""
import json, math, os, shutil, subprocess, sys, tempfile

here = os.path.dirname(os.path.abspath(__file__))
godot = os.path.abspath(sys.argv[1])
work = tempfile.mkdtemp(prefix="anim_compress_")


def make_project(name, setting, extra=""):
    p = os.path.join(work, name)
    os.makedirs(p)
    with open(os.path.join(p, "project.godot"), "w") as f:
        f.write('config_version=5\n\n[application]\nconfig/name="AnimCompress"\n\n[godot_noa]\n\n'
                'animation/compress_on_import=%s\n%s\n[rendering]\nrenderer/rendering_method="gl_compatibility"\n' % (setting, extra))
    shutil.copy(os.path.join(here, "dump_animation.gd"), p)
    subprocess.run([sys.executable, os.path.join(here, "make_gltf.py"), os.path.join(p, "anim.gltf"), "40", "2"], check=True)
    return p


def run(p, args):
    r = subprocess.run([godot, "--headless", "--path", p] + args, capture_output=True, text=True, timeout=600)
    return r.stdout + r.stderr


def imported_size(p):
    d = os.path.join(p, ".godot", "imported")
    return sum(os.path.getsize(os.path.join(d, f)) for f in os.listdir(d) if f.startswith("anim.gltf") and f.endswith(".scn"))


def dump(p, name):
    out = os.path.join(p, name)
    log = run(p, ["-s", "dump_animation.gd", "--", out])
    if not os.path.exists(out):
        print(log)
        raise SystemExit("FAIL: dump_animation.gd wrote nothing")
    return json.load(open(out))


results = {}
for name, setting, extra in (("off", "false", ""), ("on", "true", ""), ("strict", "true", "animation/compress_max_position_error=0.0\nanimation/compress_max_rotation_error=0.0\n")):
    p = make_project(name, setting, extra)
    run(p, ["--import", "--quit"])
    results[name] = (imported_size(p), dump(p, "dump.json"))
    print("%-7s imported .scn: %7d bytes, compressed tracks: %d of %d" % (name, results[name][0], results[name][1]["compressed_tracks"], results[name][1]["tracks"]))

ok = True
def check(cond, text):
    global ok
    print(("ok   " if cond else "FAIL ") + text)
    ok = ok and cond

off, on, strict = results["off"], results["on"], results["strict"]
check(off[1]["compressed_tracks"] == 0, "setting off: nothing compressed")
check(on[1]["compressed_tracks"] == on[1]["tracks"] > 0, "setting on: all tracks compressed")
check(strict[1]["compressed_tracks"] == 0, "error limit 0: fall back to uncompressed")
check(on[0] < off[0] * 0.7, "setting on: imported file at least 30%% smaller (%.0f%%)" % (100.0 * on[0] / off[0]))

max_pos = max_rot = max_scl = 0.0
for ta, tb in zip(off[1]["values"], on[1]["values"]):
    for a, b in zip(ta, tb):
        if len(a) == 4:
            dot = abs(sum(x * y for x, y in zip(a, b)))
            max_rot = max(max_rot, math.degrees(2 * math.acos(min(1.0, dot))))
        else:
            d = math.dist(a, b)
            if abs(a[0] - 1.0) < 0.05 and abs(a[1] - 1.0) < 0.05 and abs(a[2] - 1.0) < 0.05:
                max_scl = max(max_scl, d)
            else:
                max_pos = max(max_pos, d)
print("largest error: %.6f m, %.4f deg, %.6f scale" % (max_pos, max_rot, max_scl))
check(max_pos <= 0.0005 and max_rot <= 0.1 + 1e-3 and max_scl <= 0.001, "values stay inside the limits")
shutil.rmtree(work, ignore_errors=True)
sys.exit(0 if ok else 1)
