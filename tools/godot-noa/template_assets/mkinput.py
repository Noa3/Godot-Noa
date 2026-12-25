# ruff: noqa: UP031
"""Writes the `input/...` project settings (as Godot text) of the genre starters into a template.json.

Usage: mkinput.py <template.json> third|first|platformer
"""

import json
import sys

PATH, KIND = sys.argv[1], sys.argv[2]
COMMON = 'resource_local_to_scene":false,"resource_name":"","device":-1'


def key(physical):
    return (
        f'Object(InputEventKey,"{COMMON},"window_id":0,"alt_pressed":false,"shift_pressed":false,'
        f'"ctrl_pressed":false,"meta_pressed":false,"pressed":false,"keycode":0,"physical_keycode":{physical},'
        '"key_label":0,"unicode":0,"location":0,"echo":false,"script":null)'
    )


def axis(index, value):
    return f'Object(InputEventJoypadMotion,"{COMMON},"axis":{index},"axis_value":{value},"script":null)'


def button(index):
    return (
        f'Object(InputEventJoypadButton,"{COMMON},"button_index":{index},"pressed":false,"pressure":0.0,"script":null)'
    )


def action(*events, deadzone=0.2):
    return '{\n"deadzone": %s,\n"events": [%s]\n}' % (deadzone, ", ".join(events))


KEY_W, KEY_A, KEY_S, KEY_D, KEY_F = 87, 65, 83, 68, 70
KEY_SPACE, KEY_SHIFT = 32, 4194325
KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT = 4194320, 4194322, 4194319, 4194321

KEY_W2 = 87
if KIND == "platformer":
    settings = {
        "input/move_left": action(key(KEY_A), key(KEY_LEFT), axis(0, -1.0)),
        "input/move_right": action(key(KEY_D), key(KEY_RIGHT), axis(0, 1.0)),
        "input/jump": action(key(KEY_SPACE), key(KEY_W2), key(KEY_UP), button(0)),
    }
else:
    settings = {
        "input/move_forward": action(key(KEY_W), key(KEY_UP), axis(1, -1.0)),
        "input/move_back": action(key(KEY_S), key(KEY_DOWN), axis(1, 1.0)),
        "input/move_left": action(key(KEY_A), key(KEY_LEFT), axis(0, -1.0)),
        "input/move_right": action(key(KEY_D), key(KEY_RIGHT), axis(0, 1.0)),
        "input/jump": action(key(KEY_SPACE), button(0)),
        "input/sprint": action(key(KEY_SHIFT), button(7)),
        "input/look_left": action(axis(2, -1.0)),
        "input/look_right": action(axis(2, 1.0)),
        "input/look_up": action(axis(3, -1.0)),
        "input/look_down": action(axis(3, 1.0)),
    }
if KIND == "first":
    settings["input/flashlight"] = action(key(KEY_F), button(3))

with open(PATH, encoding="utf-8") as fh:
    meta = json.load(fh)
for k in [k for k in meta["settings"] if k.startswith("input/")]:
    del meta["settings"][k]
meta["settings"].update(settings)
with open(PATH, "w", encoding="utf-8", newline="\n") as fh:
    json.dump(meta, fh, indent="\t", ensure_ascii=False)
    fh.write("\n")
