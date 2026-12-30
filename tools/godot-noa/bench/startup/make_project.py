#!/usr/bin/env python3
# ruff: noqa: UP031
"""Generate a synthetic project for the start-up measurement.

  make_project.py out_dir [--size empty|large]

empty: one scene, one script.
large: 300 scenes (each ~40 nodes with a script), 400 scripts, 200 textures (512x512), 60 materials,
       a main scene that instances 12 of the scenes and uses 8 textures, 3 autoloads.
Only the standard library plus numpy and Pillow are needed.
"""

import argparse
import os
import random

import numpy as np
from PIL import Image


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)


SCRIPT = """extends Node3D

@export var speed := 1.0
var counter := 0
var data: Array[int] = []

func _ready() -> void:
	for i in range(8):
		data.append(i * %d)

func _process(delta: float) -> void:
	counter += 1
	rotate_y(delta * speed)

func helper_%d(a: int, b: float) -> float:
	var total := 0.0
	for i in range(a):
		total += b * float(i)
	return total
"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--size", choices=["empty", "large"], default="large")
    args = ap.parse_args()
    out = args.out
    large = args.size == "large"
    rnd = random.Random(1)

    scenes = 300 if large else 0
    scripts = 400 if large else 0
    textures = 200 if large else 0
    materials = 60 if large else 0

    autoloads = ""
    if large:
        for i in range(3):
            write(os.path.join(out, "autoload/auto%d.gd" % i), "extends Node\n\nfunc _ready() -> void:\n\tpass\n")
        autoloads = "\n[autoload]\n" + "".join('Auto%d="*res://autoload/auto%d.gd"\n' % (i, i) for i in range(3))

    write(
        os.path.join(out, "project.godot"),
        f"""config_version=5

[application]
config/name="StartupTest"
run/main_scene="res://main.tscn"
{autoloads}
[rendering]
renderer/rendering_method="forward_plus"
""",
    )

    for i in range(scripts):
        write(os.path.join(out, "scripts/s%03d.gd" % i), SCRIPT % (i, i))

    for i in range(textures):
        arr = (np.random.RandomState(i).rand(512, 512, 3) * 255).astype(np.uint8)
        # Smooth a little so it is not pure noise (still compresses poorly, like real photos).
        arr = ((arr.astype(np.uint16) + np.roll(arr, 1, 0) + np.roll(arr, 1, 1)) // 3).astype(np.uint8)
        os.makedirs(os.path.join(out, "textures"), exist_ok=True)
        Image.fromarray(arr).save(os.path.join(out, "textures/t%03d.png" % i))

    for i in range(materials):
        write(
            os.path.join(out, "materials/m%02d.tres" % i),
            """[gd_resource type="StandardMaterial3D" load_steps=2 format=3]

[ext_resource type="Texture2D" path="res://textures/t%03d.png" id="1"]

[resource]
albedo_texture = ExtResource("1")
roughness = 0.%d
"""
            % (i, rnd.randint(1, 9)),
        )

    for i in range(scenes):
        lines = [
            "[gd_scene load_steps=3 format=3]\n",
            '[ext_resource type="Script" path="res://scripts/s%03d.gd" id="1"]' % (i % max(scripts, 1)),
            '[ext_resource type="Material" path="res://materials/m%02d.tres" id="2"]' % (i % max(materials, 1)),
            '[sub_resource type="BoxMesh" id="BoxMesh_1"]\n',
            '[node name="Root" type="Node3D"]\nscript = ExtResource("1")\n',
        ]
        for n in range(40):
            lines.append(
                '[node name="Mesh%d" type="MeshInstance3D" parent="."]\ntransform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, %d, 0, %d)\nmesh = SubResource("BoxMesh_1")\nsurface_material_override/0 = ExtResource("2")\n'
                % (n, n, i % 20)
            )
        write(os.path.join(out, "scenes/sc%03d.tscn" % i), "\n".join(lines))

    main_lines = ["[gd_scene format=3]\n"]
    ids = 1
    if large:
        for k in range(12):
            main_lines.append('[ext_resource type="PackedScene" path="res://scenes/sc%03d.tscn" id="%d"]' % (k, ids))
            ids += 1
    main_lines.append('\n[node name="Main" type="Node3D"]\n')
    main_lines.append(
        '[node name="Camera3D" type="Camera3D" parent="."]\ntransform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 2, 12)\n'
    )
    main_lines.append(
        '[node name="Light" type="DirectionalLight3D" parent="."]\ntransform = Transform3D(1, 0, 0, 0, 0.7, 0.7, 0, -0.7, 0.7, 0, 5, 0)\n'
    )
    if large:
        for k in range(12):
            main_lines.append(
                '[node name="Inst%d" parent="." instance=ExtResource("%d")]\ntransform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, %d, 0, 0)\n'
                % (k, k + 1, k * 3 - 18)
            )
    write(os.path.join(out, "main.tscn"), "\n".join(main_lines))
    if not large:
        write(os.path.join(out, "main.gd"), "extends Node3D\n")


if __name__ == "__main__":
    main()
