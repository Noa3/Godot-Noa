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
_shapes: dict[str, str] = {}


def sub(text):
    subs.append(text + "\n")


def node(name, typ, parent, body="", groups=None):
    head = f'[node name="{name}" type="{typ}" parent="{parent}"'
    if groups:
        head += " groups=[" + ", ".join(f'"{g}"' for g in groups) + "]"
    nodes.append(head + "]\n" + body + ("\n" if body and not body.endswith("\n") else ""))


def rect_shape(w, h):
    key = "Rect_%d_%d" % (w, h)
    if key not in _shapes:
        _shapes[key] = key
        sub('[sub_resource type="RectangleShape2D" id="%s"]\nsize = Vector2(%d, %d)\n' % (key, w, h))
    return key


def script(name):
    key = "script_" + name
    if key not in _shapes:
        _shapes[key] = key
        ext.append('[ext_resource type="Script" path="res://scripts/%s.gd" id="%s"]' % (name, key))
    return key


ext: list[str] = []
W = 4800
GROUND_TOP = 940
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

nodes.append('[node name="Main" type="Node2D"]\n')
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
for i, (nm, scale, base, amp, freq, color) in enumerate([
    ("Far", 0.15, 760, 90, 1.0, col(0.52, 0.42, 0.64)),
    ("Mid", 0.35, 840, 110, 2.0, col(0.32, 0.31, 0.54)),
    ("Near", 0.6, 930, 90, 3.0, col(0.2, 0.25, 0.4)),
]):
    node(
        nm,
        "ParallaxLayer",
        "Parallax",
        "motion_scale = Vector2(%s, 1)\nmotion_mirroring = Vector2(2400, 0)\n" % f(scale),
    )
    node(
        "Hills",
        "Polygon2D",
        "Parallax/" + nm,
        f"color = {color}\npolygon = {vec(*hills(2400, base, amp, i * 1.7, freq))}\n",
    )


def lamp(name, parent, pos, color, energy, scale):
    node(
        name,
        "PointLight2D",
        parent,
        f'position = Vector2({f(pos[0])}, {f(pos[1])})\ncolor = {col(*color)}\nenergy = {f(energy)}\ntexture = SubResource("Tex_light")\ntexture_scale = {f(scale)}\n',
    )


def solid(name, pos, size, top_color, body_color, edge_color, parent=".", typ="StaticBody2D", extra=""):
    """A platform: a body with a collision shape and a rounded look made of polygons."""
    w, h = size
    node(name, typ, parent, f"position = Vector2({f(pos[0])}, {f(pos[1])})\n{extra}")
    path = name if parent == "." else parent + "/" + name
    node("Collision", "CollisionShape2D", path, f'shape = SubResource("{rect_shape(w, h)}")\n')
    node(
        "Outline", "Polygon2D", path, f"color = {col(*edge_color)}\npolygon = {vec(*rounded_rect(w + 8, h + 8, 14))}\n"
    )
    node("Body", "Polygon2D", path, f"color = {col(*body_color)}\npolygon = {vec(*rounded_rect(w, h, 12))}\n")
    node(
        "Top",
        "Polygon2D",
        path,
        f"color = {col(*top_color)}\npolygon = {vec(*[(x, min(y, -h / 2 + 14) if y > -h / 2 + 14 else y) for x, y in rounded_rect(w, h, 12)])}\n",
    )


GRASS, DIRT, EDGE = (0.45, 0.78, 0.40), (0.52, 0.38, 0.33), (0.10, 0.08, 0.14)
STONE = (0.42, 0.40, 0.58)

# ground with two gaps (the second one needs the moving platform)
node("Level", "Node2D", ".")
for nm, x0, x1 in (("Ground1", 0, 1500), ("Ground2", 1780, 3000), ("Ground3", 3720, W)):
    solid(nm, ((x0 + x1) / 2, GROUND_TOP + 80), (x1 - x0, 160), GRASS, DIRT, EDGE, "Level")
for nm, x in (("WallLeft", -20), ("WallRight", W + 20)):
    node(nm, "StaticBody2D", "Level", "position = Vector2(%d, 540)\n" % x)
    node("Collision", "CollisionShape2D", "Level/" + nm, 'shape = SubResource("%s")\n' % rect_shape(40, 1400))
for nm, pos in (
    ("Platform1", (600, 800)),
    ("Platform2", (1000, 660)),
    ("Platform3", (1400, 780)),
    ("Platform4", (2240, 760)),
    ("Platform5", (2640, 620)),
    ("Platform6", (4050, 780)),
    ("Platform7", (4400, 640)),
):
    solid(nm, pos, (300, 40), GRASS, STONE, EDGE, "Level")

# the moving platform: it carries the player over the wide gap
solid(
    "MovingPlatform",
    (3150, 960),
    (180, 34),
    (0.95, 0.75, 0.35),
    (0.55, 0.40, 0.30),
    EDGE,
    "Level",
    "AnimatableBody2D",
    f'sync_to_physics = true\nscript = ExtResource("{script("moving_platform")}")\n',
)

# spikes hurt: hazards send the player back to the last flag
for i, x in enumerate((2060, 3980)):
    node(
        "Spikes%d" % i,
        "Area2D",
        "Level",
        f'position = Vector2({x}, {GROUND_TOP})\ncollision_layer = 0\ncollision_mask = 2\nscript = ExtResource("{script("hazard")}")\n',
    )
    node(
        "Collision",
        "CollisionShape2D",
        "Level/Spikes%d" % i,
        'position = Vector2(0, -14)\nshape = SubResource("%s")\n' % rect_shape(110, 28),
    )
    for k in range(3):
        node(
            "Spike%d" % k,
            "Polygon2D",
            "Level/Spikes%d" % i,
            f"position = Vector2({(k - 1) * 36}, 0)\ncolor = {col(0.85, 0.88, 0.95)}\npolygon = {vec((-18, 0), (0, -46), (18, 0))}\n",
        )

# flags: the first two are checkpoints, the last one is the goal
FLAG_POLE = vec((-3, 0), (3, 0), (3, -120), (-3, -120))
FLAG_CLOTH = vec((3, -120), (3, -80), (56, -100))
for nm, x, kind in (("Checkpoint1", 1860, "checkpoint"), ("Checkpoint2", 3790, "checkpoint"), ("Goal", 4650, "goal")):
    node(
        nm,
        "Area2D",
        "Level",
        f'position = Vector2({x}, {GROUND_TOP})\ncollision_layer = 0\ncollision_mask = 2\nscript = ExtResource("{script(kind)}")\n',
        groups=[kind + "s" if kind == "checkpoint" else "goal"],
    )
    node(
        "Collision",
        "CollisionShape2D",
        "Level/" + nm,
        'position = Vector2(0, -60)\nshape = SubResource("%s")\n' % rect_shape(70, 140),
    )
    node("Pole", "Polygon2D", "Level/" + nm, f"color = {col(0.82, 0.82, 0.9)}\npolygon = {FLAG_POLE}\n")
    node("Cloth", "Polygon2D", "Level/" + nm, f"color = {col(0.5, 0.5, 0.6)}\npolygon = {FLAG_CLOTH}\n")

# gems
for i, (x, y) in enumerate((
    (600, 730),
    (1000, 590),
    (1400, 710),
    (1640, 820),
    (2240, 690),
    (2640, 550),
    (3150, 800),
    (3450, 700),
    (4050, 710),
    (4400, 570),
)):
    node(
        "Gem%d" % i,
        "Area2D",
        "Level",
        f'position = Vector2({x}, {y})\ncollision_layer = 0\ncollision_mask = 2\nscript = ExtResource("{script("gem")}")\n',
        groups=["gems"],
    )
    node("Collision", "CollisionShape2D", "Level/Gem%d" % i, 'shape = SubResource("%s")\n' % rect_shape(40, 50))
    node(
        "Shape",
        "Polygon2D",
        "Level/Gem%d" % i,
        f"modulate = {col(2.6, 1.3, 0.4)}\npolygon = {vec((0, -24), (16, 0), (0, 24), (-16, 0))}\n",
    )
    lamp("Glow", "Level/Gem%d" % i, (0, 0), (1.0, 0.65, 0.25), 0.8, 1.4)

# scenery
for i, x in enumerate((180, 860, 1300, 2100, 2500, 3300, 4200, 4500)):
    if 3000 < x < 3720:
        continue
    node(
        "Crystal%d" % i,
        "Polygon2D",
        "Level",
        "position = Vector2(%d, %d)\nmodulate = %s\npolygon = %s\n"
        % (x, GROUND_TOP, col(0.8, 1.6, 2.2), vec((-14, 0), (-8, -44), (0, -70), (8, -40), (16, 0))),
    )
    lamp("Glow", "Level/Crystal%d" % i, (0, -30), (0.45, 0.8, 1.0), 0.7, 2.2)
node(
    "Fireflies",
    "CPUParticles2D",
    ".",
    "position = Vector2(%d, 600)\namount = 90\nlifetime = 7.0\npreprocess = 7.0\nlocal_coords = true\nemission_shape = 3\nemission_rect_extents = Vector2(%d, 360)\ndirection = Vector2(0, -1)\nspread = 180.0\ngravity = Vector2(0, 0)\ninitial_velocity_min = 6.0\ninitial_velocity_max = 22.0\nscale_amount_min = 2.0\nscale_amount_max = 4.0\ncolor = %s\n"
    % (W / 2, W / 2, col(2.2, 2.0, 0.8)),
)

# player: a round little hero, built from polygons (the same look as the 2D sample)
node(
    "Player",
    "CharacterBody2D",
    ".",
    f'position = Vector2(200, 900)\ncollision_layer = 2\ncollision_mask = 1\nscript = ExtResource("{script("player")}")\n',
)
node("Collision", "CollisionShape2D", "Player", 'shape = SubResource("%s")\n' % rect_shape(44, 70))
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

node("UI", "CanvasLayer", ".", f'script = ExtResource("{script("ui")}")\n')
LABEL = f"theme_override_colors/font_color = {col(1, 1, 1)}\ntheme_override_colors/font_shadow_color = {col(0, 0, 0, 0.7)}\ntheme_override_constants/shadow_offset_x = 2\ntheme_override_constants/shadow_offset_y = 2\ntheme_override_font_sizes/font_size = 28\n"
node(
    "Hint",
    "Label",
    "UI",
    "offset_left = 24.0\noffset_top = 16.0\noffset_right = 1300.0\noffset_bottom = 60.0\n" + LABEL,
)
node(
    "GemCount",
    "Label",
    "UI",
    "layout_mode = 1\nanchors_preset = 1\nanchor_left = 1.0\nanchor_right = 1.0\noffset_left = -360.0\noffset_top = 16.0\noffset_right = -24.0\noffset_bottom = 60.0\ngrow_horizontal = 0\nhorizontal_alignment = 2\n"
    + LABEL,
)
node(
    "Message",
    "Label",
    "UI",
    "layout_mode = 1\nanchors_preset = 8\nanchor_left = 0.5\nanchor_top = 0.5\nanchor_right = 0.5\nanchor_bottom = 0.5\noffset_left = -500.0\noffset_top = -60.0\noffset_right = 500.0\noffset_bottom = 60.0\ngrow_horizontal = 2\ngrow_vertical = 2\nhorizontal_alignment = 1\nvertical_alignment = 1\nvisible = false\n"
    + LABEL.replace("font_size = 28", "font_size = 56"),
)

head = "[gd_scene format=3]\n\n" + "\n".join(ext) + "\n\n"
os.makedirs(OUT, exist_ok=True)
open(os.path.join(OUT, "main.tscn"), "w", newline="\n").write(head + "\n".join(subs) + "\n" + "\n".join(nodes))
print("ok platformer")
