# Erzeugt das Testprojekt fuer den Export-Atlas (siehe README.md). Aufruf: make_project.py <Order mit art/ und scenes/>
import colorsys
import random
import sys

from PIL import Image, ImageDraw

root = sys.argv[1]


def tile(name, w, h, hue):
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    r, g, b = [int(c * 255) for c in colorsys.hsv_to_rgb(hue, 0.8, 0.9)]
    d.rectangle([1, 1, w - 2, h - 2], fill=(r, g, b, 255), outline=(0, 0, 0, 255))
    d.line([0, 0, w, h], fill=(255, 255, 255, 255))
    im.save(f"{root}/art/{name}.png")


for i in range(12):
    tile(f"gem{i}", 24 + (i % 3) * 8, 24 + (i % 4) * 4, i / 12)
for i in range(4):
    tile(f"anim{i}", 32, 32, 0.1 + i * 0.2)
for n, h in [("shaded", 0.5), ("repeat", 0.6), ("scripted", 0.7), ("withnormal", 0.8), ("withnormal_n", 0.0)]:
    tile(n, 32, 32, h)
tile("big", 600, 600, 0.3)
tile("ui_icon", 16, 16, 0.2)
tile("lonely", 20, 20, 0.9)


def ext(tex):
    s = f"[gd_scene load_steps={len(tex) + 3} format=3]\n\n"
    for k, p in tex:
        s += f'[ext_resource type="Texture2D" path="res://art/{p}.png" id="{k}"]\n'
    return s


tex = (
    [(f"g{i}", f"gem{i}") for i in range(12)]
    + [
        ("sh", "shaded"),
        ("rp", "repeat"),
        ("sc", "scripted"),
        ("bg", "big"),
        ("wn", "withnormal"),
        ("wnn", "withnormal_n"),
    ]
    + [(f"a{i}", f"anim{i}") for i in range(4)]
)
s = ext(tex)
s += """
[sub_resource type="Shader" id="sh1"]
code = "shader_type canvas_item;\\nvoid fragment() { COLOR = texture(TEXTURE, UV) * vec4(1.0,0.9,0.9,1.0); }"

[sub_resource type="ShaderMaterial" id="mat1"]
shader = SubResource("sh1")

[sub_resource type="CanvasTexture" id="ct1"]
diffuse_texture = ExtResource("wn")
normal_texture = ExtResource("wnn")

[sub_resource type="SpriteFrames" id="sf1"]
animations = [{
"frames": [{"duration": 1.0, "texture": ExtResource("a0")}, {"duration": 1.0, "texture": ExtResource("a1")}, {"duration": 1.0, "texture": ExtResource("a2")}, {"duration": 1.0, "texture": ExtResource("a3")}],
"loop": true,
"name": &"default",
"speed": 5.0
}]

[node name="Level1" type="Node2D"]
"""
random.seed(3)
order = list(range(12)) * 4
random.shuffle(order)
for k, i in enumerate(order):
    s += f'\n[node name="Gem{k}" type="Sprite2D" parent="."]\nposition = Vector2({40 + (k % 16) * 70}, {40 + (k // 16) * 60})\ntexture = ExtResource("g{i}")\n'
s += '\n[node name="Shaded" type="Sprite2D" parent="."]\nposition = Vector2(100, 400)\nmaterial = SubResource("mat1")\ntexture = ExtResource("sh")\n'
s += '\n[node name="Repeat" type="Sprite2D" parent="."]\nposition = Vector2(200, 400)\ntexture_repeat = 2\ntexture = ExtResource("rp")\n'
s += '\n[node name="Scripted" type="Sprite2D" parent="."]\nposition = Vector2(300, 400)\ntexture = ExtResource("sc")\n'
s += '\n[node name="Big" type="Sprite2D" parent="."]\nposition = Vector2(700, 500)\nscale = Vector2(0.2, 0.2)\ntexture = ExtResource("bg")\n'
s += '\n[node name="Lit" type="Sprite2D" parent="."]\nposition = Vector2(400, 400)\ntexture = SubResource("ct1")\n'
s += '\n[node name="Anim" type="AnimatedSprite2D" parent="."]\nposition = Vector2(500, 400)\nsprite_frames = SubResource("sf1")\nautoplay = "default"\n'
open(f"{root}/scenes/level1.tscn", "w").write(s)

s = ext([("i", "ui_icon"), ("l", "lonely"), ("g0", "gem0")])
s += '\n[node name="Ui" type="Control"]\nlayout_mode = 3\nanchors_preset = 0\n'
for k in range(3):
    s += f'\n[node name="Icon{k}" type="TextureRect" parent="."]\nlayout_mode = 0\noffset_left = {10 + k * 20}\noffset_top = 10\noffset_right = {26 + k * 20}\noffset_bottom = 26\ntexture = ExtResource("i")\n'
s += '\n[node name="Lonely" type="TextureRect" parent="."]\nlayout_mode = 0\noffset_left = 100\noffset_top = 10\noffset_right = 120\noffset_bottom = 30\ntexture = ExtResource("l")\n'
open(f"{root}/scenes/ui.tscn", "w").write(s)

open(f"{root}/main.gd", "w").write("""extends Node

const SCRIPTED := "res://art/scripted.png"

func _ready() -> void:
	var level: Node = load("res://scenes/level1.tscn").instantiate()
	add_child(level)
	var ui: Node = load("res://scenes/ui.tscn").instantiate()
	add_child(ui)
	var scripted := load(SCRIPTED)
	print("scripted texture class: ", scripted.get_class())
	var classes := {}
	for n in level.get_children():
		if n is Sprite2D and n.texture:
			var key: String = str(n.name)
			if key.begins_with("Gem"):
				key = "Gem"
			classes[key] = n.texture.get_class()
	for n in ui.get_children():
		classes["Ui/" + str(n.name)] = n.texture.get_class()
	print("texture classes: ", classes)
	for i in range(6):
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	print("DRAWCALLS ", RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME))
	var shot := OS.get_environment("SHOT")
	get_viewport().get_texture().get_image().save_png(shot if shot != "" else "/tmp/atlas_shot.png")
	get_tree().quit()
""")
open(f"{root}/main.tscn", "w").write(
    '[gd_scene load_steps=2 format=3]\n\n[ext_resource type="Script" path="res://main.gd" id="1"]\n\n[node name="Main" type="Node"]\nscript = ExtResource("1")\n'
)
open(f"{root}/project.godot", "w").write("""config_version=5

[application]
config/name="AtlasExportTest"
run/main_scene="res://main.tscn"

[display]
window/size/viewport_width=1200
window/size/viewport_height=600

[rendering]
renderer/rendering_method="mobile"
textures/canvas_textures/default_texture_filter=0
""")
open(f"{root}/export_presets.cfg", "w").write("""[preset.0]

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
encryption_include_filters=""
encryption_exclude_filters=""
seed=0
encrypt_pck=false
encrypt_directory=false
script_export_mode=2

[preset.0.options]

binary_format/embed_pck=false
texture_format/s3tc_bptc=true
texture_format/etc2_astc=false
""")
