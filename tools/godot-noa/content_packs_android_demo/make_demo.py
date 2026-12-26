#!/usr/bin/env python3
"""Makes a tiny game for trying Content Packs background downloads on a phone.

    python3 make_demo.py <empty folder>

The game has one Remote group ("big", about 12 MB of random pixels, so the download takes a moment) and a screen with
three buttons: start the background download, load the content, cancel. Steps for the phone: see
docs/godot-noa/CONTENT_PACKS.md, "Try it on a phone".
"""

import random
import struct
import sys
import zlib
from pathlib import Path


def png(path: Path, w: int, h: int, seed: int) -> None:
    rnd = random.Random(seed)
    raw = b"".join(b"\x00" + rnd.randbytes(w * 3) for _ in range(h))

    def chunk(tag: bytes, data: bytes) -> bytes:
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    path.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(raw, 1))
        + chunk(b"IEND", b"")
    )


PROJECT = """config_version=5

[application]

config/name="ContentPacksPhoneTest"
run/main_scene="res://main.tscn"
config/features=PackedStringArray("4.9")

[display]

window/stretch/mode="canvas_items"
"""

MAIN_TSCN = """[gd_scene load_steps=2 format=3]

[ext_resource type="Script" path="res://main.gd" id="1"]

[node name="Main" type="Control"]
layout_mode = 3
anchors_preset = 15
anchor_right = 1.0
anchor_bottom = 1.0
script = ExtResource("1")
"""

BIG_TSCN = """[gd_scene load_steps=2 format=3]

[ext_resource type="Texture2D" path="res://big/noise.png" id="1"]

[node name="Big" type="Sprite2D"]
texture = ExtResource("1")
"""

GROUPS = """[gd_resource type="ContentGroups" format=3]

[sub_resource type="ContentEntry" id="entry"]
asset_path = "res://big"
address = "big"

[sub_resource type="ContentGroup" id="group"]
group_name = "big"
delivery = 2
entries = [SubResource("entry")]

[resource]
groups = [SubResource("group")]
"""

MAIN_GD = """extends Control
# Godot-Noa: try Content Packs background downloads. Start, close the game (or watch a video), open it again.

var status := Label.new()

func _ready() -> void:
	var box := VBoxContainer.new()
	box.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT, Control.PRESET_MODE_MINSIZE, 24)
	add_child(box)
	status.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	status.add_theme_font_size_override("font_size", 28)
	box.add_child(status)
	for item in [["1. Download in the background", _start], ["2. Load the content", _load], ["Cancel the download", _cancel]]:
		var b := Button.new()
		b.text = item[0]
		b.custom_minimum_size = Vector2(0, 110)
		b.add_theme_font_size_override("font_size", 30)
		b.pressed.connect(item[1])
		box.add_child(b)
	var timer := Timer.new()
	timer.wait_time = 1.0
	timer.autostart = true
	timer.timeout.connect(_refresh)
	add_child(timer)
	_refresh()

func _refresh() -> void:
	var text := "Supported here: %s\\n" % ContentPacks.is_background_download_supported()
	text += "Catalog: %s (%s)\\n" % [ContentPacks.get_catalog_version(), ContentPacks.get_catalog_source()]
	text += "On the device: %s\\n" % ContentPacks.is_available("big/big.tscn")
	var s: Dictionary = ContentPacks.get_background_status("big/big.tscn")
	text += "Background: %s  %d / %d bytes" % [s.state, s.received, s.total]
	status.text = text

func _start() -> void:
	var r: Dictionary = ContentPacks.start_background_download("big/big.tscn", false)
	status.text = "Start: " + str(r)

func _cancel() -> void:
	ContentPacks.cancel_background_download("big/big.tscn")

func _load() -> void:
	var op = ContentPacks.load_asset("big/big.tscn")
	status.text = "Loading..."
	await op.completed
	status.text = ("Loaded: OK" if op.succeeded() else "Failed: " + op.get_error_message())
	if op.succeeded():
		ContentPacks.release(op)
"""

PRESET = """[preset.0]

name="Linux"
platform="Linux"
runnable=true
advanced_options=false
dedicated_server=false
custom_features=""
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path=""
script_export_mode=0

[preset.0.options]

godot_noa/content_packs/base_url="http://127.0.0.1:8000"
"""


def main() -> None:
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    out = Path(sys.argv[1])
    if out.exists() and any(out.iterdir()):
        sys.exit(f"{out} is not empty.")
    (out / "big").mkdir(parents=True, exist_ok=True)
    png(out / "big" / "noise.png", 2048, 2048, 7)
    (out / "project.godot").write_text(PROJECT)
    (out / "main.tscn").write_text(MAIN_TSCN)
    (out / "main.gd").write_text(MAIN_GD)
    (out / "big" / "big.tscn").write_text(BIG_TSCN)
    (out / "content_groups.tres").write_text(GROUPS)
    (out / "export_presets.cfg").write_text(PRESET)
    print(f"Game written to {out}. Open it in the Godot-Noa editor.")


if __name__ == "__main__":
    main()
