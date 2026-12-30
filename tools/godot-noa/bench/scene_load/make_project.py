#!/usr/bin/env python3
# ruff: noqa: UP031
"""Generate a synthetic project for the scene loading measurement.

  make_project.py out_dir [--scale 1.0] [--seed 1]

Scale 1.0: 96 textures (512x512, half lossless, half VRAM compressed after the import step), 48 .obj meshes
(about 12 000 triangles each), 96 materials, 96 scripts (300 lines), 24 small sub scenes and one main
scene that references all of them. The order of the [ext_resource] lines in the .tscn is the order of first
use (the same as the editor writes it).

Besides the project this writes `manifest.json` (all files by group) and `gen_report.txt`. After this, run
the editor once with `--headless --import --path out_dir` (run.py does it), then `finish_import.py` to switch
the odd textures to VRAM compression and import again (run.py does that too).
Only the standard library plus numpy and Pillow are needed.
"""

import argparse
import json
import math
import os
import random

import numpy as np
from PIL import Image

BASE = {"textures": 96, "meshes": 48, "scripts": 96, "scenes": 24}


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)


SCRIPT = """extends Node3D
# Synthetic script %(n)d: only here to be parsed, analyzed and compiled.

@export var speed := 1.0
@export var label := "script_%(n)d"
var counter := 0
var data: Array[int] = []
var table := {}

func _ready() -> void:
	for i in range(8):
		data.append(i * %(n)d)
		table[i] = str(i)

func _process(delta: float) -> void:
	counter += 1
	rotate_y(delta * speed)

%(funcs)s
"""

FUNC = """func helper_%(n)d_%(k)d(a: int, b: float) -> float:
	var total := 0.0
	for i in range(a):
		if i %% 2 == 0:
			total += b * float(i) + %(k)d.0
		else:
			total -= b / float(i + 1)
	var d := {"a": a, "b": b, "k": %(k)d}
	for key in d:
		total += float(str(d[key]).length())
	return total

"""


def make_texture(path, rnd, size=512):
    # Smooth gradients plus noise: compresses like a photo-ish texture, not like flat colour.
    x = np.linspace(0, 1, size, dtype=np.float32)
    xx, yy = np.meshgrid(x, x)
    fx, fy, ph = rnd.uniform(2, 9), rnd.uniform(2, 9), rnd.uniform(0, 6)
    base = 0.5 + 0.35 * np.sin(fx * xx * math.tau + ph) * np.cos(fy * yy * math.tau)
    noise = np.random.RandomState(rnd.randrange(1 << 30)).rand(size, size, 3).astype(np.float32)
    img = np.stack([base, base * rnd.uniform(0.6, 1.0), base * rnd.uniform(0.4, 1.0)], axis=-1)
    img = np.clip(img * 0.85 + noise * 0.15, 0, 1)
    Image.fromarray((img * 255).astype(np.uint8), "RGB").save(path)


def make_obj(path, rnd, rings=78):
    # A bumpy UV sphere; rings x (2 * rings) quads = about 12 000 triangles at rings=78.
    seg = rings * 2
    amp = rnd.uniform(0.05, 0.2)
    f1, f2 = rnd.randint(3, 9), rnd.randint(3, 9)
    lines = []
    for i in range(rings + 1):
        v = math.pi * i / rings
        for j in range(seg):
            u = math.tau * j / seg
            r = 1.0 + amp * math.sin(f1 * v) * math.cos(f2 * u)
            lines.append(
                "v %.5f %.5f %.5f" % (r * math.sin(v) * math.cos(u), r * math.cos(v), r * math.sin(v) * math.sin(u))
            )
    for i in range(rings + 1):
        for j in range(seg):
            lines.append("vt %.5f %.5f" % (j / seg, 1 - i / rings))
    for i in range(rings):
        for j in range(seg):
            a = i * seg + j + 1
            b = i * seg + (j + 1) % seg + 1
            c = (i + 1) * seg + j + 1
            d = (i + 1) * seg + (j + 1) % seg + 1
            lines.append("f %d/%d %d/%d %d/%d" % (a, a, c, c, b, b))
            lines.append("f %d/%d %d/%d %d/%d" % (b, b, c, c, d, d))
    with open(path, "w") as f:
        f.write("o m\n" + "\n".join(lines) + "\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--scale", type=float, default=1.0)
    ap.add_argument("--seed", type=int, default=1)
    args = ap.parse_args()
    out = args.out
    rnd = random.Random(args.seed)
    n = {k: max(1, int(v * args.scale)) for k, v in BASE.items()}

    write(
        os.path.join(out, "project.godot"),
        """config_version=5

[application]
config/name="SceneLoadTest"
run/main_scene="res://main.tscn"

[rendering]
renderer/rendering_method="forward_plus"
""",
    )

    man = {"textures": [], "meshes": [], "scripts": [], "materials": [], "scenes": [], "main": "res://main.tscn"}

    for i in range(n["textures"]):
        p = "textures/t%03d.png" % i
        os.makedirs(os.path.join(out, "textures"), exist_ok=True)
        make_texture(os.path.join(out, p), rnd)
        man["textures"].append("res://" + p)
    for i in range(n["meshes"]):
        p = "models/m%03d.obj" % i
        os.makedirs(os.path.join(out, "models"), exist_ok=True)
        make_obj(os.path.join(out, p), rnd)
        man["meshes"].append("res://" + p)
    for i in range(n["scripts"]):
        funcs = "".join(FUNC % {"n": i, "k": k} for k in range(12))
        write(os.path.join(out, "scripts/s%03d.gd" % i), SCRIPT % {"n": i, "funcs": funcs})
        man["scripts"].append("res://scripts/s%03d.gd" % i)
    # One material per script index; every material uses one texture.
    for i in range(n["scripts"]):
        tex = man["textures"][i % n["textures"]]
        write(
            os.path.join(out, "materials/mat%03d.tres" % i),
            '[gd_resource type="StandardMaterial3D" load_steps=2 format=3]\n\n[ext_resource type="Texture2D" path="%s" id="1"]\n\n[resource]\nalbedo_texture = ExtResource("1")\nroughness = 0.6\n'
            % tex,
        )
        man["materials"].append("res://materials/mat%03d.tres" % i)

    # Sub scenes: Node3D (script) with 3 mesh instances. They are small scenes instanced by the main scene.
    for k in range(n["scenes"]):
        ext = []
        body = []
        ids = {}

        def ext_id(kind, path):
            if path not in ids:
                ids[path] = str(len(ids) + 1)
                ext.append('[ext_resource type="%s" path="%s" id="%s"]' % (kind, path, ids[path]))
            return ids[path]

        s = ext_id("Script", man["scripts"][(k * 3) % n["scripts"]])
        body.append('[node name="Sub%d" type="Node3D"]\nscript = ExtResource("%s")\n' % (k, s))
        for q in range(3):
            m = ext_id("ArrayMesh", man["meshes"][(k * 3 + q) % n["meshes"]])
            mat = ext_id("Material", man["materials"][(k * 3 + q) % n["scripts"]])
            body.append(
                '[node name="Mesh%d" type="MeshInstance3D" parent="."]\ntransform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, %d, 0, 0)\nmesh = ExtResource("%s")\nsurface_material_override/0 = ExtResource("%s")\n'
                % (q, q * 3, m, mat)
            )
        write(
            os.path.join(out, "scenes/sub%03d.tscn" % k),
            "[gd_scene load_steps=%d format=3]\n\n" % (len(ext) + 1) + "\n".join(ext) + "\n\n" + "\n".join(body),
        )
        man["scenes"].append("res://scenes/sub%03d.tscn" % k)

    # Main scene. ext_resources in order of first use.
    ext = []
    body = ['[node name="Main" type="Node3D"]\n']
    ids = {}

    def ext_id(kind, path):
        if path not in ids:
            ids[path] = str(len(ids) + 1)
            ext.append('[ext_resource type="%s" path="%s" id="%s"]' % (kind, path, ids[path]))
        return ids[path]

    for k in range(n["scenes"]):
        sid = ext_id("PackedScene", man["scenes"][k])
        body.append(
            '[node name="Inst%d" parent="." instance=ExtResource("%s")]\ntransform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, %d)\n'
            % (k, sid, k * 3)
        )
    # The rest of the scripts, meshes and materials sit directly in the main scene.
    for i in range(n["scripts"]):
        sid = ext_id("Script", man["scripts"][i])
        mid = ext_id("ArrayMesh", man["meshes"][i % n["meshes"]])
        mat = ext_id("Material", man["materials"][i])
        body.append(
            '[node name="Obj%d" type="MeshInstance3D" parent="."]\ntransform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, %d, 3, %d)\nmesh = ExtResource("%s")\nsurface_material_override/0 = ExtResource("%s")\nscript = ExtResource("%s")\n'
            % (i, (i % 12) * 3, (i // 12) * 3, mid, mat, sid)
        )
    write(
        os.path.join(out, "main.tscn"),
        "[gd_scene load_steps=%d format=3]\n\n" % (len(ext) + 1) + "\n".join(ext) + "\n\n" + "\n".join(body),
    )

    with open(os.path.join(out, "manifest.json"), "w") as f:
        json.dump(man, f, indent=1)
    write(
        os.path.join(out, "gen_report.txt"),
        "scale %.2f: %d textures, %d meshes, %d scripts, %d materials, %d sub scenes\n"
        % (args.scale, n["textures"], n["meshes"], n["scripts"], len(man["materials"]), n["scenes"]),
    )
    print(open(os.path.join(out, "gen_report.txt")).read().strip())


if __name__ == "__main__":
    main()
