#!/usr/bin/env python3
# ruff: noqa: UP031
"""Fills the shader cache of a finished editor build and puts it next to the binary.

Without it, the first start of every project compiles the editor's shaders (about 1 s of the start on a cold project).
The editor looks for `editor_shader_cache/` next to its executable and reads it after the project's own cache.
A file from another build or another driver is never found (its name holds the hash of the shader source) and a
file that does not load is recompiled, so a stale or foreign cache is harmless.

Run it once per finished build and per rendering driver you ship:

    python3 tools/godot-noa/shader_cache/bake_editor_shader_cache.py --godot bin/godot.linuxbsd.editor.x86_64
    python3 tools/godot-noa/shader_cache/bake_editor_shader_cache.py --godot godot.windows.editor.x86_64.exe --driver d3d12

Add `--xvfb` on a machine without a display. Prints the size of what was added.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile

PROJECT_GODOT = """config_version=5

[application]

config/name="shader_cache_bake"
run/main_scene="res://main.tscn"
config/features=PackedStringArray("4.9", "Forward Plus")
"""

# A 3D scene, so that the 3D editor and its default sky, light and material shaders are compiled too.
MAIN_SCENE = """[gd_scene load_steps=5 format=3]

[sub_resource type="ProceduralSkyMaterial" id="sky_material"]

[sub_resource type="Sky" id="sky"]
sky_material = SubResource("sky_material")

[sub_resource type="Environment" id="env"]
background_mode = 2
sky = SubResource("sky")

[sub_resource type="BoxMesh" id="box"]

[node name="Main" type="Node3D"]

[node name="WorldEnvironment" type="WorldEnvironment" parent="."]
environment = SubResource("env")

[node name="Sun" type="DirectionalLight3D" parent="."]
transform = Transform3D(1, 0, 0, 0, 0.7, 0.7, 0, -0.7, 0.7, 0, 3, 0)
shadow_enabled = true

[node name="Box" type="MeshInstance3D" parent="."]
mesh = SubResource("box")

[node name="Camera" type="Camera3D" parent="."]
transform = Transform3D(1, 0, 0, 0, 0.94, 0.34, 0, -0.34, 0.94, 0, 1.5, 4)
"""


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--godot", required=True, help="editor binary of the build that is shipped")
    ap.add_argument("--out", help="output folder (default: editor_shader_cache next to the binary)")
    ap.add_argument(
        "--driver", help="rendering driver to bake for, e.g. vulkan, d3d12, metal (default: the editor's default)"
    )
    ap.add_argument("--xvfb", action="store_true", help="run under xvfb-run")
    ap.add_argument("--timeout", type=int, default=300, help="seconds to wait for the editor (default 300)")
    args = ap.parse_args()

    godot = os.path.abspath(args.godot)
    out = os.path.abspath(args.out) if args.out else os.path.join(os.path.dirname(godot), "editor_shader_cache")

    work = tempfile.mkdtemp(prefix="shader_cache_bake_")
    home = os.path.join(work, "home")
    proj = os.path.join(work, "project")
    os.makedirs(home)
    os.makedirs(proj)
    with open(os.path.join(proj, "project.godot"), "w") as f:
        f.write(PROJECT_GODOT)
    with open(os.path.join(proj, "main.tscn"), "w") as f:
        f.write(MAIN_SCENE)

    timeline = os.path.join(work, "timeline.json")
    cmd = [
        godot,
        "--editor",
        "--single-window",
        "--path",
        proj,
        "--startup-timeline",
        timeline,
        "--startup-timeline-quit",
    ]
    if args.driver:
        cmd += ["--rendering-driver", args.driver]
    if args.xvfb:
        cmd = ["xvfb-run", "-a"] + cmd
    env = dict(os.environ)
    env["HOME"] = home
    for key in ("XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME"):
        env[key] = os.path.join(home, key.lower())

    try:
        subprocess.run(
            cmd, env=env, timeout=args.timeout, check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
        )
    except subprocess.TimeoutExpired:
        print("The editor did not reach idle within %d s." % args.timeout, file=sys.stderr)
        shutil.rmtree(work, ignore_errors=True)
        return 1

    cache = os.path.join(proj, ".godot", "shader_cache")
    if not os.path.isdir(cache):
        print(
            "The editor wrote no shader cache (%s). Is the build an editor build with a rendering device?" % cache,
            file=sys.stderr,
        )
        shutil.rmtree(work, ignore_errors=True)
        return 1

    # Merge into an existing folder, so several drivers can be baked one after the other.
    shutil.copytree(cache, out, dirs_exist_ok=True)
    total = 0
    count = 0
    for root, _dirs, files in os.walk(out):
        for name in files:
            total += os.path.getsize(os.path.join(root, name))
            count += 1
    print("Shader cache: %d files, %.1f MiB in %s" % (count, total / (1024 * 1024), out))
    shutil.rmtree(work, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
