#!/usr/bin/env python3
"""Hang check for parallel scene loading with scripts that `preload` each other.

  run.py --godot <editor or game binary> [--runs 200] [--jobs 3] [--work /tmp/parallel_load_hang]

Generates a project (40 scenes whose scripts `preload` helper scripts and scenes and use two autoloads), imports it,
then starts the binary many times, each time doing one SceneTree.change_scene_to_file() with
`application/run/parallel_scene_loading` off and on, and on together with `application/run/scripts_in_sequence_when_parallel` ("on_seq"). A start that does not finish in 30 s counts as a hang.

Result on 2026-12-29 (cloud, 4 cores): before the loader and worker pool fixes, off 0 hangs and on 2 to 7 % hangs;
after them, 0 of 1998 for both. The table is in docs/godot-noa/SCENE_LOADING.md. Without `preload`: 0 of 200.
Run it with --runs 1000 or more (about 6 minutes per 1000 on 4 cores with --jobs 3); it must print 0 hangs for "on".
"""
# ruff: noqa: UP031

import argparse
import os
import subprocess
import sys
import threading

N = 40


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)


def make_project(d):
    write(
        d + "/project.godot",
        'config_version=5\n\n[application]\nconfig/name="ParallelLoadHang"\nrun/main_scene="res://main.tscn"\n\n[autoload]\nGame="*res://game.gd"\nAudio="*res://audio.gd"\n',
    )
    write(
        d + "/game.gd",
        'extends Node\nvar score := 0\nconst Helper = preload("res://helper.gd")\nfunc add(n): score += Helper.double(n)\n',
    )
    write(d + "/audio.gd", "extends Node\nfunc play(x): return Game.score + x\n")
    write(d + "/helper.gd", "extends RefCounted\nstatic func double(n): return n * 2\n")
    write(
        d + "/run.gd",
        'extends SceneTree\nfunc _initialize() -> void:\n\tvar m := OS.get_cmdline_user_args()[0]\n\tProjectSettings.set_setting("application/run/parallel_scene_loading", m != "off")\n'
        '\tProjectSettings.set_setting("application/run/scripts_in_sequence_when_parallel", m == "on_seq")\n'
        '\tvar err := change_scene_to_file("res://main.tscn")\n\tawait process_frame\n\tawait process_frame\n'
        '\tprint("RESULT err=", err, " children=", current_scene.get_child_count() if current_scene else -1)\n\tquit(0)\n',
    )
    for i in range(N):
        write(
            d + "/s/s%d.gd" % i,
            'extends Node3D\nconst Helper = preload("res://helper.gd")\nconst Sub = preload("res://s/sub%d.tscn")\n@export var v := %d\nfunc _ready() -> void:\n\tGame.add(v)\n\tAudio.play(v)\n\tHelper.double(v)\n'
            % (i, i),
        )
        write(d + "/s/sub%d.gd" % i, "extends Node3D\nfunc _ready() -> void:\n\tGame.add(%d)\n" % i)
        write(
            d + "/s/sub%d.tscn" % i,
            '[gd_scene load_steps=2 format=3]\n\n[ext_resource type="Script" path="res://s/sub%d.gd" id="1"]\n\n[node name="Sub%d" type="Node3D"]\nscript = ExtResource("1")\n'
            % (i, i),
        )
        write(
            d + "/s/n%d.tscn" % i,
            '[gd_scene load_steps=3 format=3]\n\n[ext_resource type="Script" path="res://s/s%d.gd" id="1"]\n[ext_resource type="PackedScene" path="res://s/sub%d.tscn" id="2"]\n\n[node name="N%d" type="Node3D"]\nscript = ExtResource("1")\n\n[node name="Child" parent="." instance=ExtResource("2")]\n'
            % (i, (i + 7) % N, i),
        )
    ext = "".join('[ext_resource type="PackedScene" path="res://s/n%d.tscn" id="%d"]\n' % (i, i + 1) for i in range(N))
    nodes = "".join('\n[node name="I%d" parent="." instance=ExtResource("%d")]\n' % (i, i + 1) for i in range(N))
    write(
        d + "/main.tscn",
        '[gd_scene load_steps=%d format=3]\n\n%s\n[node name="Main" type="Node3D"]\n%s' % (N + 1, ext, nodes),
    )


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--godot", required=True)
    ap.add_argument("--runs", type=int, default=200)
    ap.add_argument("--jobs", type=int, default=3)
    ap.add_argument("--work", default="/tmp/parallel_load_hang")
    args = ap.parse_args()
    godot = os.path.abspath(args.godot)
    proj = os.path.join(args.work, "project")
    make_project(proj)
    subprocess.run([godot, "--headless", "--path", proj, "--import"], capture_output=True)

    totals = {}
    lock = threading.Lock()

    def worker(mode, count):
        hang = wrong = 0
        for _ in range(count):
            try:
                r = subprocess.run(
                    [godot, "--headless", "--path", proj, "--script", "res://run.gd", "--", mode],
                    capture_output=True,
                    text=True,
                    timeout=30,
                )
                if "RESULT err=0 children=%d" % N not in r.stdout:
                    wrong += 1
            except subprocess.TimeoutExpired:
                hang += 1
                wrong += 1
        with lock:
            t = totals.setdefault(mode, [0, 0, 0])
            t[0] += count
            t[1] += hang
            t[2] += wrong

    for mode in ["off", "on", "on_seq"]:
        threads = [threading.Thread(target=worker, args=(mode, args.runs // args.jobs)) for _ in range(args.jobs)]
        [t.start() for t in threads]
        [t.join() for t in threads]
        runs, hang, wrong = totals[mode]
        print(
            "parallel_scene_loading %-6s: %d runs, %d hangs, %d without the expected result" % (mode, runs, hang, wrong)
        )
    sys.exit(0 if all(totals[m][2] == 0 for m in totals) else 1)


if __name__ == "__main__":
    main()
