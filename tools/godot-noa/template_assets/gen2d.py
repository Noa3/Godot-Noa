# ruff: noqa: UP031
import math
import os
import sys

OUT = sys.argv[1]


def f(x):
    s = (f"{x:.4f}").rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def col(r, g, b, a=1):
    return f"Color({f(r)}, {f(g)}, {f(b)}, {f(a)})"


def vec(*pts):
    return "PackedVector2Array({})".format(", ".join(f"{f(x)}, {f(y)}" for x, y in pts))


def rounded_rect(w, h, r, seg=5):
    pts = []
    corners = [
        (w / 2 - r, -h / 2 + r, -90),
        (w / 2 - r, h / 2 - r, 0),
        (-w / 2 + r, h / 2 - r, 90),
        (-w / 2 + r, -h / 2 + r, 180),
    ]
    for cx, cy, start in corners:
        for i in range(seg + 1):
            a = math.radians(start + 90 * i / seg)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def circle(r, n=40, cx=0, cy=0):
    return [(cx + r * math.cos(2 * math.pi * i / n), cy + r * math.sin(2 * math.pi * i / n)) for i in range(n)]


def hills(width, base, amp, seed, freq):
    pts = [(0, 1200)]
    n = 48
    for i in range(n + 1):
        x = width * i / n
        y = base - amp * (
            0.6 * math.sin(2 * math.pi * freq * i / n + seed)
            + 0.4 * math.sin(2 * math.pi * (freq * 2 + 1) * i / n + seed * 2.1)
        )
        pts.append((x, y))
    pts.append((width, 1200))
    return pts


subs: list[str] = []
nodes: list[str] = []


def sub(text):
    subs.append(text + "\n")


def node(name, typ, parent, body=""):
    nodes.append(
        '[node name="{}" type="{}" parent="{}"]\n{}'.format(
            name, typ, parent, body + ("\n" if body and not body.endswith("\n") else "")
        )
    )


W = 2400
sub(
    '[sub_resource type="Environment" id="Env_2d"]\nbackground_mode = 3\nglow_enabled = true\nglow_intensity = 1.0\nglow_blend_mode = 1\nglow_hdr_threshold = 0.95\nadjustment_enabled = true\nadjustment_saturation = 1.1\n'
)
sub(
    '[sub_resource type="Gradient" id="Grad_sky"]\noffsets = PackedFloat32Array(0, 0.55, 1)\ncolors = PackedColorArray(0.16, 0.22, 0.5, 1, 0.62, 0.45, 0.62, 1, 0.98, 0.7, 0.5, 1)\n'
)
sub(
    '[sub_resource type="GradientTexture2D" id="Tex_sky"]\ngradient = SubResource("Grad_sky")\nwidth = 16\nheight = 512\nfill_from = Vector2(0.5, 0)\nfill_to = Vector2(0.5, 1)\n'
)
sub(
    '[sub_resource type="Gradient" id="Grad_light"]\noffsets = PackedFloat32Array(0, 1)\ncolors = PackedColorArray(1, 1, 1, 1, 1, 1, 1, 0)\n'
)
sub(
    '[sub_resource type="GradientTexture2D" id="Tex_light"]\ngradient = SubResource("Grad_light")\nwidth = 256\nheight = 256\nfill = 1\nfill_from = Vector2(0.5, 0.5)\nfill_to = Vector2(0.5, 0)\n'
)
sub('[sub_resource type="RectangleShape2D" id="Shape_ground"]\nsize = Vector2(%d, 160)\n' % W)
sub('[sub_resource type="RectangleShape2D" id="Shape_platform"]\nsize = Vector2(300, 40)\n')
sub('[sub_resource type="RectangleShape2D" id="Shape_wall"]\nsize = Vector2(40, 1400)\n')
sub('[sub_resource type="RectangleShape2D" id="Shape_player"]\nsize = Vector2(44, 70)\n')

node("Main", "Node2D", ".") if False else nodes.append('[node name="Main" type="Node2D"]\n')
node("WorldEnvironment", "WorldEnvironment", ".", 'environment = SubResource("Env_2d")\n')
node("CanvasModulate", "CanvasModulate", ".", f"color = {col(0.86, 0.84, 0.98)}\n")

# sky + parallax
node("Background", "CanvasLayer", ".", "layer = -2\n")
node(
    "Sky",
    "TextureRect",
    "Background",
    'anchors_preset = 15\nanchor_right = 1.0\nanchor_bottom = 1.0\ngrow_horizontal = 2\ngrow_vertical = 2\ntexture = SubResource("Tex_sky")\nexpand_mode = 1\n',
)
node(
    "Sun",
    "Polygon2D",
    "Background",
    f"position = Vector2(1400, 640)\nmodulate = {col(1.5, 1.1, 0.75)}\npolygon = {vec(*circle(80))}\n",
)
node("Parallax", "ParallaxBackground", ".", "layer = -1\n")
layers = [
    ("Far", 0.15, 760, 90, 1.0, col(0.52, 0.42, 0.64)),
    ("Mid", 0.35, 840, 110, 2.0, col(0.32, 0.31, 0.54)),
    ("Near", 0.6, 930, 90, 3.0, col(0.2, 0.25, 0.4)),
]
for i, (nm, scale, base, amp, freq, color) in enumerate(layers):
    node(
        nm,
        "ParallaxLayer",
        "Parallax",
        "motion_scale = Vector2(%s, 1)\nmotion_mirroring = Vector2(%d, 0)\n" % (f(scale), W),
    )
    node(
        "Hills",
        "Polygon2D",
        "Parallax/" + nm,
        f"color = {color}\npolygon = {vec(*hills(W, base, amp, i * 1.7, freq))}\n",
    )


def solid(name, pos, shape, size, top_color, body_color, edge_color):
    w, h = size
    node(name, "StaticBody2D", ".", f"position = Vector2({f(pos[0])}, {f(pos[1])})\n")
    node("Collision", "CollisionShape2D", name, f'shape = SubResource("{shape}")\n')
    node(
        "Outline", "Polygon2D", name, f"color = {col(*edge_color)}\npolygon = {vec(*rounded_rect(w + 8, h + 8, 14))}\n"
    )
    node("Body", "Polygon2D", name, f"color = {col(*body_color)}\npolygon = {vec(*rounded_rect(w, h, 12))}\n")
    # lighter strip along the top edge (grass / lit stone)
    node(
        "Top",
        "Polygon2D",
        name,
        f"color = {col(*top_color)}\npolygon = {vec(*[(x, min(y, -h / 2 + 14) if y > -h / 2 + 14 else y) for x, y in rounded_rect(w, h, 12)])}\n",
    )


solid("Ground", (W / 2, 1020), "Shape_ground", (W, 160), (0.45, 0.78, 0.40), (0.52, 0.38, 0.33), (0.10, 0.08, 0.14))
for nm, pos in (
    ("Platform1", (560, 800)),
    ("Platform2", (980, 640)),
    ("Platform3", (1420, 780)),
    ("Platform4", (1820, 600)),
    ("Platform5", (2120, 820)),
):
    solid(nm, pos, "Shape_platform", (300, 40), (0.46, 0.78, 0.42), (0.42, 0.40, 0.58), (0.10, 0.08, 0.16))
for nm, x in (("WallLeft", -20), ("WallRight", W + 20)):
    node(nm, "StaticBody2D", ".", "position = Vector2(%d, 540)\n" % x)
    node("Collision", "CollisionShape2D", nm, 'shape = SubResource("Shape_wall")\n')


def lamp(name, parent, pos, color, energy, scale):
    node(
        name,
        "PointLight2D",
        parent,
        f'position = Vector2({f(pos[0])}, {f(pos[1])})\ncolor = {col(*color)}\nenergy = {f(energy)}\ntexture = SubResource("Tex_light")\ntexture_scale = {f(scale)}\n',
    )


# gems on platforms
for nm, (x, y) in (
    ("GemA", (560, 740)),
    ("GemB", (980, 580)),
    ("GemC", (1420, 720)),
    ("GemD", (1820, 540)),
    ("GemE", (2120, 760)),
):
    node(
        nm,
        "Polygon2D",
        ".",
        f"position = Vector2({f(x)}, {f(y)})\nmodulate = {col(2.6, 1.3, 0.4)}\npolygon = {vec((0, -24), (16, 0), (0, 24), (-16, 0))}\n",
    )
    lamp("Glow", nm, (0, 0), (1.0, 0.65, 0.25), 0.8, 1.4)
# crystals and tufts as scenery
for i, x in enumerate((180, 760, 1240, 1650, 2300)):
    node(
        "Crystal%d" % i,
        "Polygon2D",
        ".",
        "position = Vector2(%d, 940)\nmodulate = %s\npolygon = %s\n"
        % (x, col(0.8, 1.6, 2.2), vec((-14, 0), (-8, -44), (0, -70), (8, -40), (16, 0))),
    )
    lamp("Glow", "Crystal%d" % i, (0, -30), (0.45, 0.8, 1.0), 0.7, 2.2)
lamp("LampLeft", ".", (300, 760), (1.0, 0.78, 0.5), 0.8, 5.0)
lamp("LampRight", ".", (1700, 700), (0.55, 0.7, 1.0), 0.8, 5.0)

# fireflies
node(
    "Fireflies",
    "CPUParticles2D",
    ".",
    "position = Vector2(%d, 600)\namount = 36\nlifetime = 7.0\npreprocess = 7.0\nlocal_coords = true\nemission_shape = 3\nemission_rect_extents = Vector2(%d, 360)\ndirection = Vector2(0, -1)\nspread = 180.0\ngravity = Vector2(0, 0)\ninitial_velocity_min = 6.0\ninitial_velocity_max = 22.0\nscale_amount_min = 2.0\nscale_amount_max = 4.0\ncolor = %s\n"
    % (W / 2, W / 2, col(2.2, 2.0, 0.8)),
)

# player: round little hero with an antenna, built from polygons
node("Player", "CharacterBody2D", ".", 'position = Vector2(200, 900)\nscript = ExtResource("1_player")\n')
node("Collision", "CollisionShape2D", "Player", 'shape = SubResource("Shape_player")\n')
node("Visual", "Node2D", "Player", "position = Vector2(0, 35)\n")  # pivot at the feet for squash and stretch
V = "Player/Visual"
node(
    "Outline",
    "Polygon2D",
    V,
    f"position = Vector2(0, -35)\ncolor = {col(0.05, 0.08, 0.16)}\npolygon = {vec(*rounded_rect(58, 78, 26))}\n",
)
node(
    "Body",
    "Polygon2D",
    V,
    f"position = Vector2(0, -35)\ncolor = {col(0.32, 0.72, 1.0)}\npolygon = {vec(*rounded_rect(50, 70, 22))}\n",
)
node(
    "Belly",
    "Polygon2D",
    V,
    f"position = Vector2(0, -26)\ncolor = {col(0.7, 0.9, 1.0)}\npolygon = {vec(*rounded_rect(30, 34, 14))}\n",
)
node("EyeL", "Polygon2D", V, f"position = Vector2(-9, -50)\ncolor = {col(1, 1, 1)}\npolygon = {vec(*circle(8, 20))}\n")
node("EyeR", "Polygon2D", V, f"position = Vector2(11, -50)\ncolor = {col(1, 1, 1)}\npolygon = {vec(*circle(8, 20))}\n")
node(
    "PupilL",
    "Polygon2D",
    V,
    f"position = Vector2(-7, -50)\ncolor = {col(0.05, 0.08, 0.2)}\npolygon = {vec(*circle(4, 14))}\n",
)
node(
    "PupilR",
    "Polygon2D",
    V,
    f"position = Vector2(13, -50)\ncolor = {col(0.05, 0.08, 0.2)}\npolygon = {vec(*circle(4, 14))}\n",
)
node(
    "Antenna",
    "Polygon2D",
    V,
    f"position = Vector2(0, -72)\ncolor = {col(0.05, 0.08, 0.16)}\npolygon = {vec((-2, 0), (2, 0), (3, -14), (-3, -14))}\n",
)
node(
    "Bulb",
    "Polygon2D",
    V,
    f"position = Vector2(0, -88)\nmodulate = {col(2.4, 1.5, 0.5)}\npolygon = {vec(*circle(6, 16))}\n",
)
lamp("Light", "Player", (0, -10), (0.7, 0.88, 1.0), 1.0, 3.2)
node(
    "Camera",
    "Camera2D",
    "Player",
    "position_smoothing_enabled = true\nposition_smoothing_speed = 7.0\nlimit_left = 0\nlimit_top = 0\nlimit_right = %d\nlimit_bottom = 1080\n"
    % W,
)

node("UI", "CanvasLayer", ".")
node(
    "Info",
    "Label",
    "UI",
    f'offset_left = 24.0\noffset_top = 16.0\noffset_right = 1100.0\noffset_bottom = 60.0\ntext = "A / D or arrow keys: move    Space or W: jump"\ntheme_override_colors/font_color = {col(1, 1, 1)}\ntheme_override_colors/font_shadow_color = {col(0, 0, 0, 0.7)}\ntheme_override_constants/shadow_offset_x = 2\ntheme_override_constants/shadow_offset_y = 2\ntheme_override_font_sizes/font_size = 28\n',
)

head = '[gd_scene format=3]\n\n[ext_resource type="Script" path="res://scripts/player.gd" id="1_player"]\n\n'
os.makedirs(OUT, exist_ok=True)
open(os.path.join(OUT, "main.tscn"), "w", newline="\n").write(head + "\n".join(subs) + "\n" + "\n".join(nodes))

PLAYER = """extends CharacterBody2D
## Platformer movement for the sample scene. A / D or left / right to move, Space or W to jump.
## The character squashes and stretches a little, which makes jumping and landing feel better.

const SPEED := 460.0
const JUMP_VELOCITY := -820.0

var gravity: float = ProjectSettings.get_setting("physics/2d/default_gravity")
var _was_on_floor := true
var _facing := 1.0
var _squash := 0.0

@onready var visual: Node2D = $Visual


func _physics_process(delta: float) -> void:
	if not is_on_floor():
		velocity.y += gravity * 1.15 * delta
	var jump := Input.is_physical_key_pressed(KEY_SPACE) or Input.is_physical_key_pressed(KEY_W) or Input.is_physical_key_pressed(KEY_UP)
	if jump and is_on_floor():
		velocity.y = JUMP_VELOCITY
	var direction := 0.0
	if Input.is_physical_key_pressed(KEY_A) or Input.is_physical_key_pressed(KEY_LEFT):
		direction -= 1.0
	if Input.is_physical_key_pressed(KEY_D) or Input.is_physical_key_pressed(KEY_RIGHT):
		direction += 1.0
	velocity.x = move_toward(velocity.x, direction * SPEED, SPEED * 9.0 * delta)
	move_and_slide()

	if direction != 0.0:
		_facing = signf(direction)
	# Stretched while moving up or down, squashed when landing.
	var target := clampf(absf(velocity.y) / 2200.0, 0.0, 0.25)
	if is_on_floor() and not _was_on_floor:
		_squash = -0.3
	_squash = lerpf(_squash, target, 12.0 * delta)
	visual.scale = Vector2(_facing * (1.0 - _squash * 0.6), 1.0 + _squash)
	_was_on_floor = is_on_floor()
"""
open(os.path.join(OUT, "player.gd"), "w", newline="\n").write(PLAYER)
print("ok 2d")
