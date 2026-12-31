# ruff: noqa: UP031
"""Generates main.tscn and default_env.tres of the 3D genre starters.

Usage: gen_genre.py <outdir> third|first

Both starters share the same small level (plaza, ramp, platform, jumping stones, crates, trees, collectible orbs).
They differ in the player: a figure made of simple shapes with a camera on a spring arm (third person), or a
camera at eye height with a flashlight (first person).
"""

import math
import os
import random
import sys

import scenelib as S

OUT, KIND = sys.argv[1], sys.argv[2]
THIRD = KIND == "third"
rnd = random.Random(31)
GROUND = 0.0
# The loops below reuse these names for numbers with and without decimals.
x: float
y: float
z: float
s: float
top: float
length: float
ry: float
sx: float
sz: float

S.script("player")
S.script("orb")
S.script("ui")
if THIRD:
    S.script("camera_rig")

# ---------------------------------------------------------------- materials
S.material("grass", "grass", 0.25)
S.material("floor", "floor_tiles", 0.5)
S.material("rock", "rock", 0.4)
S.material("wood", "wood", 0.5)
S.material("bark", albedo=(0.30, 0.20, 0.12))
S.material("birch", albedo=(0.80, 0.78, 0.72), roughness=0.9)
S.material("leaf", albedo=(0.17, 0.30, 0.11))
S.material("leaf2", albedo=(0.27, 0.40, 0.12))
S.material("leaf3", albedo=(0.44, 0.40, 0.12))
S.material("pine", albedo=(0.07, 0.19, 0.12))
S.material("suit", albedo=(0.95, 0.42, 0.10), roughness=0.4)
S.material("dark", albedo=(0.08, 0.09, 0.11), roughness=0.5)
S.material("visor", albedo=(0.02, 0.05, 0.08), roughness=0.1, emission=(0.25, 0.85, 1.0), energy=2.5)
S.material("orb", albedo=(1.0, 0.75, 0.2), roughness=0.2, emission=(1.0, 0.7, 0.15), energy=4.0)

# ---------------------------------------------------------------- world
S.nodes.append('[node name="Main" type="Node3D"]\n')
S.add(
    "WorldEnvironment",
    "WorldEnvironment",
    ".",
    'environment = ExtResource("{}")\n'.format(S.ext_res("Environment", "res://default_env.tres", "env_default")),
)
S.add(
    "Sun",
    "DirectionalLight3D",
    ".",
    f"transform = {S.T((0, 8, 0), (-42, 38, 0))}\nlight_color = {S.col(1.0, 0.93, 0.80)}\nlight_energy = 1.35\nlight_angular_distance = 0.5\nshadow_enabled = true\ndirectional_shadow_max_distance = 70.0\n",
)

unit_sphere = S.mesh(
    "SphereMesh", "unit_sphere", ["radial_segments = 24", "rings = 12", "radius = 0.5", "height = 1.0"]
)
unit_cone = S.mesh(
    "CylinderMesh", "unit_cone", ["top_radius = 0.0", "bottom_radius = 1.0", "height = 2.0", "radial_segments = 16"]
)
unit_trunk = S.mesh(
    "CylinderMesh", "unit_trunk", ["top_radius = 0.7", "bottom_radius = 1.0", "height = 1.0", "radial_segments = 12"]
)

# The ground: one big box to walk on, a meadow texture on top, and a plaza of stone tiles around the start.
S.add("Ground", "StaticBody3D", ".")
S.add(
    "Collision",
    "CollisionShape3D",
    "Ground",
    'transform = {}\nshape = SubResource("{}")\n'.format(
        S.T((0, -0.5, 0)), S.sub("BoxShape3D", "shape_ground", ["size = Vector3(400, 1, 400)"])
    ),
)
S.mi("Meadow", "Ground", S.mesh("PlaneMesh", "meadow", ["size = Vector2(600, 600)"]), "grass", (0, 0, 0))
S.mi("Plaza", "Ground", S.mesh("PlaneMesh", "plaza", ["size = Vector2(16, 20)"]), "floor", (0, 0.012, 2))

# Invisible walls keep the player inside the playground.
S.add("Boundary", "Node3D", ".")
for i, (x, z, sx, sz) in enumerate(((0, -24, 50, 1), (0, 24, 50, 1), (-24, 0, 1, 50), (24, 0, 1, 50))):
    S.add("Wall%d" % i, "StaticBody3D", "Boundary", f"transform = {S.T((x, 3, z))}\n")
    S.add(
        "Collision",
        "CollisionShape3D",
        "Boundary/Wall%d" % i,
        'shape = SubResource("{}")\n'.format(
            S.sub("BoxShape3D", "shape_wall%d" % i, [f"size = Vector3({sx}, 6, {sz})"])
        ),
    )

# Things to climb and jump on.
S.add("Obstacles", "Node3D", ".")
# a ramp up to a platform
S.block("Ramp", "Obstacles", (4, 0.3, 8), (12, 0.87, 0), "wood", (14.48, 0, 0), collide=True)
S.block("Platform", "Obstacles", (7, 0.4, 7), (12, 1.8, -7.2), "floor", collide=True)
# jumping stones: each one is half a meter higher
for i, (x, z, top) in enumerate(((-6, 2, 0.5), (-9, -1, 1.0), (-12, -4.5, 1.5), (-15, -9, 2.0))):
    S.block("Stone%d" % i, "Obstacles", (2.4, top, 2.4), (x, top / 2, z), "rock", collide=True)
# a pile of crates
for i, (x, y, z) in enumerate(((-3, 0.5, 11), (-4.1, 0.5, 11), (-3.55, 1.5, 11), (-3, 0.5, 12.1), (3.5, 0.5, 14))):
    S.block("Crate%d" % i, "Obstacles", (1, 1, 1), (x, y, z), "wood", (0, rnd.uniform(-12, 12), 0), collide=True)
# low rock walls around the plaza
for i, (x, z, ry, length) in enumerate(((-9.4, 4, 0, 9), (9.4, 10.5, 0, 6), (0, 13.2, 90, 8))):
    S.block("LowWall%d" % i, "Obstacles", (0.6, 0.9, length), (x, 0.45, z), "rock", (0, ry, 0), collide=True)

# A gate of two pillars and a beam gives the start area something to walk towards.
S.add("Gate", "Node3D", ".")
pillar_mesh = S.mesh(
    "CylinderMesh", "pillar", ["top_radius = 0.32", "bottom_radius = 0.38", "height = 3.6", "radial_segments = 24"]
)
for i, x in enumerate((-2.4, 2.4)):
    S.add("Pillar%d" % i, "StaticBody3D", "Gate", f"transform = {S.T((x, 1.8, -4))}\n")
    S.add(
        "Collision",
        "CollisionShape3D",
        "Gate/Pillar%d" % i,
        'shape = SubResource("{}")\n'.format(
            S.sub("CylinderShape3D", "shape_pillar", ["radius = 0.38", "height = 3.6"])
        ),
    )
    S.add(
        "Mesh",
        "MeshInstance3D",
        "Gate/Pillar%d" % i,
        'mesh = SubResource("mesh_pillar")\nsurface_material_override/0 = SubResource("mat_floor")\n',
    )
S.block("Beam", "Gate", (6.4, 0.4, 0.6), (0, 3.8, -4), "wood")
for i, x in enumerate((-1.6, -0.8, 0, 0.8, 1.6)):
    S.block("Slat%d" % i, "Gate", (0.14, 0.12, 2.4), (x, 4.05, -4), "wood")

# Bushes around the plaza.
S.add("Bushes", "Node3D", ".")
for i, (x, z) in enumerate(((-7.2, 6), (7.5, 7), (-8, -2), (8, -3), (5.5, -6.5), (-5.5, -7))):
    for k in range(3):
        sx = rnd.uniform(1.0, 1.7)
        S.mi(
            "Bush%d_%d" % (i, k),
            "Bushes",
            unit_sphere,
            ("leaf", "leaf2")[(i + k) % 2],
            (x + rnd.uniform(-0.8, 0.8), GROUND + 0.35 * sx, z + rnd.uniform(-0.8, 0.8)),
            sc=(sx, sx * 0.75, sx),
        )

# Collectible orbs: the player touches them, orb.gd reports it, ui.gd counts them.
S.add("Orbs", "Node3D", ".")
orb_shape = S.sub("SphereShape3D", "shape_orb", ["radius = 0.7"])
orb_mesh = S.mesh("SphereMesh", "orb", ["radius = 0.25", "height = 0.5", "radial_segments = 32", "rings = 16"])
for i, (x, y, z) in enumerate((
    (12, 2.8, -7),
    (-15, 3.0, -9),
    (-9, 2.0, -1),
    (0, 1.1, 0),
    (-3.5, 2.9, 11),
    (16, 1.0, 14),
)):
    S.add(
        "Orb%d" % i,
        "Area3D",
        "Orbs",
        f'transform = {S.T((x, y, z))}\ncollision_layer = 0\ncollision_mask = 2\nscript = ExtResource("script_orb")\n',
        groups=["orbs"],
    )
    S.add("Collision", "CollisionShape3D", "Orbs/Orb%d" % i, f'shape = SubResource("{orb_shape}")\n')
    S.mi("Mesh", "Orbs/Orb%d" % i, orb_mesh, "orb", (0, 0, 0), shadow="off")

# Landscape around the playground: hills, trees with trunk collision, rocks, bushes.
S.add("Scenery", "Node3D", ".")
for i, (x, z, sx, sy, sz) in enumerate((
    (-90, -120, 150, 36, 90),
    (60, -140, 190, 48, 100),
    (170, -40, 120, 30, 160),
    (-170, 10, 110, 26, 150),
    (-40, 150, 190, 30, 80),
    (110, 120, 140, 34, 90),
)):
    S.mi(
        "Hill%d" % i,
        "Scenery",
        unit_sphere,
        "grass",
        (x, GROUND - sy * 0.18, z),
        (0, rnd.uniform(0, 180), 0),
        sc=(sx, sy, sz),
    )


def trunk_body(root, name, radius, height, y):
    """A tree trunk that the player cannot walk through."""
    S.add(name, "StaticBody3D", root, f"transform = {S.T((0, y, 0))}\n")
    S.add(
        "Collision",
        "CollisionShape3D",
        root + "/" + name,
        'shape = SubResource("{}")\n'.format(
            S.sub(
                "CylinderShape3D",
                f"shape_trunk_{f_key(radius)}_{f_key(height)}",
                [f"radius = {S.f(radius)}", f"height = {S.f(height)}"],
            )
        ),
    )


def f_key(v):
    return S.f(v).replace(".", "p")


def conifer(i, x, z, s):
    root = "Scenery/Pine%d" % i
    S.add("Pine%d" % i, "Node3D", "Scenery", f"transform = {S.T((x, GROUND, z))}\n")
    trunk_body(root, "Trunk", 0.35 * s, 1.8 * s, 0.9 * s)
    S.mi("Wood", root + "/Trunk", unit_trunk, "bark", (0, 0, 0), sc=(0.35 * s, 1.8 * s, 0.35 * s))
    for k in range(4):
        r = (2.0 - 0.38 * k) * s
        S.mi("Tier%d" % k, root, unit_cone, "pine", (0, (1.6 + 1.5 * k) * s, 0), (0, 25 * k, 0), sc=(r, 0.95 * s, r))


def broadleaf(i, x, z, s, mats):
    root = "Scenery/Oak%d" % i
    S.add("Oak%d" % i, "Node3D", "Scenery", f"transform = {S.T((x, GROUND, z), (0, rnd.uniform(0, 180), 0))}\n")
    trunk_body(root, "Trunk", 0.6 * s, 3.6 * s, 1.8 * s)
    S.mi("Wood", root + "/Trunk", unit_trunk, "bark", (0, 0, 0), sc=(0.8 * s, 3.6 * s, 0.8 * s))
    for k in range(6):
        a = k * 1.05 + rnd.uniform(-0.3, 0.3)
        rr = 0 if k == 0 else rnd.uniform(1.2, 2.0) * s
        size = rnd.uniform(2.6, 3.8) * s
        S.mi(
            "Crown%d" % k,
            root,
            unit_sphere,
            mats[k % len(mats)],
            (math.cos(a) * rr, (4.6 + (0.9 if k == 0 else rnd.uniform(-0.4, 0.9))) * s, math.sin(a) * rr),
            sc=(size, size * rnd.uniform(0.7, 0.95), size),
        )


def birch(i, x, z, s):
    root = "Scenery/Birch%d" % i
    S.add("Birch%d" % i, "Node3D", "Scenery", f"transform = {S.T((x, GROUND, z))}\n")
    trunk_body(root, "Trunk", 0.24 * s, 5.2 * s, 2.6 * s)
    S.mi("Wood", root + "/Trunk", unit_trunk, "birch", (0, 0, 0), sc=(0.24 * s, 5.2 * s, 0.24 * s))
    for k in range(5):
        a = k * 2.4
        rr = 0.0 if k == 4 else 0.9 * s
        size = (2.9 - 0.25 * k) * s
        S.mi(
            "Crown%d" % k,
            root,
            unit_sphere,
            ("leaf2", "leaf3", "leaf2", "leaf")[k % 4],
            (math.cos(a) * rr, (3.8 + 0.7 * k) * s, math.sin(a) * rr),
            sc=(size, size * 0.8, size),
        )


leaf_sets = (("leaf", "leaf2", "leaf"), ("leaf2", "leaf", "leaf3"), ("leaf", "leaf", "leaf2"))
tree_spots = [
    (-20, -14, "oak", 1.1), (-10, -20, "pine", 1.2), (4, -21, "birch", 1.1), (20, -17, "pine", 1.3),
    (22, -2, "oak", 1.2), (21, 12, "birch", 1.0), (-21, 8, "pine", 1.3), (-20, 20, "oak", 1.2),
    (12, 21, "pine", 1.2), (-8, 22, "birch", 1.1), (-22, -4, "birch", 1.2), (7, -22, "oak", 1.2),
    (-30, 28, "pine", 1.6), (30, 30, "oak", 1.5), (-40, -30, "pine", 1.6), (40, -26, "pine", 1.5),
]  # fmt: skip
for i, (x, z, kind, s) in enumerate(tree_spots):
    if kind == "pine":
        conifer(i, x, z, s)
    elif kind == "oak":
        broadleaf(i, x, z, s, leaf_sets[i % 3])
    else:
        birch(i, x, z, s)

for i, (x, z) in enumerate(((16, 17), (-17, 16), (18, 4), (-18, -8), (5, -18), (-5, 19), (17, -10))):
    for k in range(2 + i % 2):
        sx = rnd.uniform(0.8, 1.7)
        S.mi(
            "Rock%d_%d" % (i, k),
            "Scenery",
            unit_sphere,
            "rock",
            (x + rnd.uniform(-1.0, 1.0), GROUND + 0.1 * sx, z + rnd.uniform(-1.0, 1.0)),
            (rnd.uniform(-10, 10), rnd.uniform(0, 180), rnd.uniform(-10, 10)),
            sc=(sx, sx * rnd.uniform(0.45, 0.8), sx * rnd.uniform(0.7, 1.1)),
        )

# ---------------------------------------------------------------- player
SPAWN = (0, 0.05, 6)
if THIRD:
    S.add(
        "Player",
        "CharacterBody3D",
        ".",
        f'transform = {S.T(SPAWN)}\ncollision_layer = 2\ncollision_mask = 1\nfloor_snap_length = 0.4\nscript = ExtResource("script_player")\n',
    )
    S.add(
        "Collision",
        "CollisionShape3D",
        "Player",
        'transform = {}\nshape = SubResource("{}")\n'.format(
            S.T((0, 0.9, 0)), S.sub("CapsuleShape3D", "shape_player", ["radius = 0.35", "height = 1.8"])
        ),
    )
    S.add("Model", "Node3D", "Player")

    def cap(key, r, h):
        return S.mesh("CapsuleMesh", key, [f"radius = {r}", f"height = {h}", "radial_segments = 24", "rings = 8"])

    S.mi("Body", "Player/Model", cap("body", 0.3, 1.0), "suit", (0, 0.95, 0))
    S.mi(
        "Head",
        "Player/Model",
        S.mesh("SphereMesh", "head", ["radius = 0.22", "height = 0.44", "radial_segments = 32", "rings = 16"]),
        "suit",
        (0, 1.62, 0),
    )
    S.mi("Visor", "Player/Model", S.box_mesh(0.3, 0.12, 0.12), "visor", (0, 1.64, -0.17))
    for side, x in (("L", -0.12), ("R", 0.12)):
        S.add("Leg" + side, "Node3D", "Player/Model", f"transform = {S.T((x, 0.55, 0))}\n")
        S.mi("Mesh", "Player/Model/Leg" + side, cap("leg", 0.1, 0.56), "dark", (0, -0.27, 0))
        S.add("Arm" + side, "Node3D", "Player/Model", f"transform = {S.T((x * 3.2, 1.3, 0))}\n")
        S.mi("Mesh", "Player/Model/Arm" + side, cap("arm", 0.08, 0.5), "dark", (0, -0.22, 0))
    S.add(
        "CameraPivot",
        "Node3D",
        "Player",
        f'transform = {S.T((0, 1.55, 0))}\nscript = ExtResource("script_camera_rig")\n',
    )
    S.add(
        "SpringArm3D",
        "SpringArm3D",
        "Player/CameraPivot",
        'spring_length = 4.2\nmargin = 0.1\nshape = SubResource("{}")\n'.format(
            S.sub("SphereShape3D", "shape_camera", ["radius = 0.25"])
        ),
    )
    S.add("Camera3D", "Camera3D", "Player/CameraPivot/SpringArm3D", "fov = 70.0\ncurrent = true\n")
else:
    S.add(
        "Player",
        "CharacterBody3D",
        ".",
        f'transform = {S.T(SPAWN)}\ncollision_layer = 2\ncollision_mask = 1\nfloor_snap_length = 0.4\nscript = ExtResource("script_player")\n',
    )
    S.add(
        "Collision",
        "CollisionShape3D",
        "Player",
        'transform = {}\nshape = SubResource("{}")\n'.format(
            S.T((0, 0.9, 0)), S.sub("CapsuleShape3D", "shape_player", ["radius = 0.35", "height = 1.8"])
        ),
    )
    S.add("Head", "Node3D", "Player", f"transform = {S.T((0, 1.62, 0))}\n")
    S.add("Camera3D", "Camera3D", "Player/Head", "fov = 75.0\nnear = 0.05\ncurrent = true\n")
    S.add(
        "Flashlight",
        "SpotLight3D",
        "Player/Head/Camera3D",
        f"visible = false\nlight_energy = 6.0\nlight_color = {S.col(1.0, 0.95, 0.85)}\nspot_range = 30.0\nspot_angle = 28.0\nspot_attenuation = 0.8\nshadow_enabled = true\n",
    )

# ---------------------------------------------------------------- user interface
S.add("UI", "CanvasLayer", ".", 'process_mode = 3\nscript = ExtResource("script_ui")\n')
S.add(
    "Hint",
    "Label",
    "UI",
    "offset_left = 16.0\noffset_top = 12.0\noffset_right = 900.0\noffset_bottom = 90.0\n"
    f"theme_override_colors/font_color = {S.col(1, 1, 1)}\ntheme_override_colors/font_shadow_color = {S.col(0, 0, 0, 0.8)}\n"
    "theme_override_constants/shadow_offset_x = 1\ntheme_override_constants/shadow_offset_y = 1\n",
)
S.add(
    "OrbCount",
    "Label",
    "UI",
    "layout_mode = 1\nanchors_preset = 1\nanchor_left = 1.0\nanchor_right = 1.0\noffset_left = -300.0\noffset_top = 12.0\noffset_right = -16.0\noffset_bottom = 50.0\ngrow_horizontal = 0\nhorizontal_alignment = 2\n"
    f"theme_override_colors/font_color = {S.col(1.0, 0.85, 0.4)}\ntheme_override_colors/font_shadow_color = {S.col(0, 0, 0, 0.8)}\n"
    "theme_override_constants/shadow_offset_x = 1\ntheme_override_constants/shadow_offset_y = 1\ntheme_override_font_sizes/font_size = 26\n",
)
FULL = "layout_mode = 1\nanchors_preset = 15\nanchor_right = 1.0\nanchor_bottom = 1.0\ngrow_horizontal = 2\ngrow_vertical = 2\n"
S.add("PauseMenu", "Control", "UI", FULL + "visible = false\n")
S.add("Dim", "ColorRect", "UI/PauseMenu", FULL + f"color = {S.col(0, 0, 0, 0.55)}\n")
S.add("Center", "CenterContainer", "UI/PauseMenu", FULL)
S.add("Panel", "PanelContainer", "UI/PauseMenu/Center", "layout_mode = 2\n")
S.add(
    "Margin",
    "MarginContainer",
    "UI/PauseMenu/Center/Panel",
    "layout_mode = 2\ntheme_override_constants/margin_left = 28\ntheme_override_constants/margin_top = 24\ntheme_override_constants/margin_right = 28\ntheme_override_constants/margin_bottom = 24\n",
)
S.add(
    "VBox",
    "VBoxContainer",
    "UI/PauseMenu/Center/Panel/Margin",
    "layout_mode = 2\ntheme_override_constants/separation = 14\n",
)
VB = "UI/PauseMenu/Center/Panel/Margin/VBox"
S.add(
    "Title",
    "Label",
    VB,
    'layout_mode = 2\ntext = "Paused"\nhorizontal_alignment = 1\ntheme_override_font_sizes/font_size = 30\n',
)
S.add("QualityRow", "HBoxContainer", VB, "layout_mode = 2\ntheme_override_constants/separation = 12\n")
S.add("QualityLabel", "Label", VB + "/QualityRow", 'layout_mode = 2\ntext = "Graphics quality"\n')
S.add("Quality", "OptionButton", VB + "/QualityRow", "layout_mode = 2\nsize_flags_horizontal = 3\n")
S.add("Resume", "Button", VB, 'layout_mode = 2\ntext = "Resume"\n')
S.add("Quit", "Button", VB, 'layout_mode = 2\ntext = "Quit"\n')

os.makedirs(OUT, exist_ok=True)
S.write_scene(os.path.join(OUT, "main.tscn"))
with open(os.path.join(OUT, "default_env.tres"), "w", newline="\n") as fh:
    fh.write(S.environment_tres())
print("ok", KIND)
