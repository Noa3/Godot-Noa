#!/usr/bin/env python3
"""Write one Godot project of the Foto-Raum comparison.

    python3 make_project.py --mode default|preset|pt --dest <new folder> --assets <assets folder> [--repo <GodotN source>]

The project settings are NOT written here by hand. They are read from the engine source, so the comparison always
tests what a new project really gets:

  default  the new-project settings as they were before the photo look (EditorNode::get_initial_settings without the
           lines between the PHOTO_LOOK markers)
  preset   all of get_initial_settings, plus the settings of the "Photo look" box (ProjectPhotoLook::get_settings),
           and the environment of default_env.tres (ProjectPhotoLook::get_environment_text)
  pt       the same as preset, with the path tracer switched on (rendering/raytracing)
"""

import argparse
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SETTING = re.compile(r'settings\["(rendering/[^"]+)"\]\s*=\s*([^;]+);')


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


# C++ names that appear as values in get_initial_settings.
ENUMS = {"OS::RENDER_SEPARATE_THREAD": "2"}


def parse_value(text):
    text = text.strip()
    if text in ENUMS:
        return ENUMS[text]
    if text in ("true", "false"):
        return text
    if re.fullmatch(r"-?\d+(\.\d+)?", text) or re.fullmatch(r'"[^"]*"', text):
        return text
    raise SystemExit(f"cannot read the value {text!r}; the extractor knows booleans, numbers and plain strings only")


def initial_settings(repo):
    """Returns (all rendering settings, the ones between the PHOTO_LOOK markers) of EditorNode::get_initial_settings."""
    src = read(os.path.join(repo, "editor", "editor_node.cpp"))
    start = src.index("HashMap<String, Variant> EditorNode::get_initial_settings()")
    end = src.index("return settings;", start)
    body = src[start:end]
    marked_start = body.index("PHOTO_LOOK_BEGIN")
    marked_end = body.index("PHOTO_LOOK_END")
    all_settings = {k: parse_value(v) for k, v in SETTING.findall(body)}
    new_settings = {k: parse_value(v) for k, v in SETTING.findall(body[marked_start:marked_end])}
    if not new_settings:
        raise SystemExit("no settings found between the PHOTO_LOOK markers in editor_node.cpp")
    return all_settings, new_settings


def photo_look(repo):
    src = read(os.path.join(repo, "editor", "project_manager", "project_photo_look.cpp"))
    settings_body = src[
        src.index("ProjectPhotoLook::get_settings()") : src.index("ProjectPhotoLook::get_environment_text()")
    ]
    settings = {
        k: parse_value(v) for k, v in re.findall(r'settings\["(rendering/[^"]+)"\]\s*=\s*([^;]+);', settings_body)
    }
    env_start = src.index('R"ENV(') + len('R"ENV(')
    env_text = src[env_start : src.index(')ENV"', env_start)]
    return settings, env_text


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--mode", required=True, choices=["default", "preset", "pt"])
    p.add_argument("--dest", required=True)
    p.add_argument("--assets", required=True)
    p.add_argument("--repo", default=os.path.abspath(os.path.join(HERE, "..", "..", "..")))
    p.add_argument(
        "--set",
        action="append",
        default=[],
        metavar="KEY=VALUE",
        help="an extra project setting, e.g. rendering/pathtracing/max_diffuse_bounces=7",
    )
    args = p.parse_args()

    all_initial, new_initial = initial_settings(args.repo)
    settings = dict(all_initial)
    photo_settings, env_text = photo_look(args.repo)
    if args.mode == "default":
        for key in new_initial:
            settings.pop(key, None)
    else:
        settings.update(photo_settings)
    if args.mode == "pt":
        settings["rendering/raytracing/enabled"] = "true"
        settings["rendering/raytracing/default_mode"] = "2"

    for item in args.set:
        key, _, value = item.partition("=")
        settings[key] = value

    os.makedirs(args.dest, exist_ok=True)
    for name in ("main.tscn", "main.gd"):
        shutil.copy(os.path.join(HERE, "project", name), os.path.join(args.dest, name))
    shutil.copy(os.path.join(HERE, "scene.json"), os.path.join(args.dest, "scene.json"))
    assets_dest = os.path.join(args.dest, "assets")
    if os.path.isdir(assets_dest):
        shutil.rmtree(assets_dest)
    shutil.copytree(args.assets, assets_dest)
    with open(os.path.join(args.dest, "photo_look_env.tres"), "w", encoding="utf-8") as f:
        f.write(env_text)

    lines = [
        "config_version=5",
        "",
        "[application]",
        "",
        f'config/name="Foto-Raum {args.mode}"',
        'run/main_scene="res://main.tscn"',
        "",
        "[display]",
        "",
        "window/size/viewport_width=960",
        "window/size/viewport_height=540",
        "window/size/resizable=false",
        "window/vsync/vsync_mode=0",
        "",
        "[rendering]",
        "",
        'renderer/rendering_method="forward_plus"',
    ]
    for key in sorted(settings):
        lines.append("{}={}".format(key[len("rendering/") :], settings[key]))
    with open(os.path.join(args.dest, "project.godot"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print(f"project {args.mode} written to {args.dest} ({len(settings)} rendering settings)")
    for key in sorted(settings):
        print("  ", key, "=", settings[key])


if __name__ == "__main__":
    sys.exit(main())
