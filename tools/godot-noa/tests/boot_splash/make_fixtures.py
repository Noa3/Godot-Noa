#!/usr/bin/env python3
"""Generates the slow-loading parts and the main scene of the boot splash test project.

Usage: python3 make_fixtures.py [count]   (default 24 parts of 250 ms each)
"""
import sys

n = int(sys.argv[1]) if len(sys.argv) > 1 else 24
lines = ['[gd_scene load_steps=%d format=3]\n' % (n + 2), '[ext_resource type="Script" path="res://main.gd" id="1"]']
for i in range(n):
    with open("part_%02d.slow" % i, "w") as f:
        f.write("slow part %d\n" % i)
    lines.append('[ext_resource type="Resource" path="res://part_%02d.slow" id="p%d"]' % (i, i))
lines.append("")
lines.append('[node name="Main" type="Control"]')
lines.append('layout_mode = 3\nanchors_preset = 15\nanchor_right = 1.0\nanchor_bottom = 1.0\nscript = ExtResource("1")')
lines.append("parts = Array[Resource]([%s])" % ", ".join('ExtResource("p%d")' % i for i in range(n)))
lines.append(
    '\n[node name="Color" type="ColorRect" parent="."]\nlayout_mode = 1\nanchors_preset = 15\nanchor_right = 1.0\n'
    'anchor_bottom = 1.0\ncolor = Color(0.16, 0.16, 0.18, 1)\n\n[node name="Label" type="Label" parent="."]\n'
    'layout_mode = 1\nanchors_preset = 8\ntext = "Game is running"\nhorizontal_alignment = 1'
)
with open("main.tscn", "w") as f:
    f.write("\n".join(lines) + "\n")
