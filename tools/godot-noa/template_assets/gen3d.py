# ruff: noqa: UP031
"""Generates the 3D template scenes (courtyard showroom). Usage: gen3d.py <outdir> <variant: high|light>"""

import math
import os
import sys

OUT, VARIANT = sys.argv[1], sys.argv[2]
HIGH = VARIANT == "high"


def f(x):
    s = (f"{x:.5f}").rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def rot(rx, ry, rz):
    rx, ry, rz = [math.radians(a) for a in (rx, ry, rz)]
    cx, sx, cy, sy, cz, sz = math.cos(rx), math.sin(rx), math.cos(ry), math.sin(ry), math.cos(rz), math.sin(rz)
    Rx = [[1, 0, 0], [0, cx, -sx], [0, sx, cx]]
    Ry = [[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]]
    Rz = [[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]]

    def mul(a, b):
        return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]

    return mul(mul(Ry, Rx), Rz)


def T(o, r=(0, 0, 0)):
    b = rot(*r)
    return "Transform3D({}, {})".format(
        ", ".join(f(b[i][j]) for i in range(3) for j in range(3)), ", ".join(f(v) for v in o)
    )


def look_at(eye, target):
    up = (0, 1, 0)
    z = [eye[i] - target[i] for i in range(3)]
    n = math.sqrt(sum(v * v for v in z))
    z = [v / n for v in z]
    x = [up[1] * z[2] - up[2] * z[1], up[2] * z[0] - up[0] * z[2], up[0] * z[1] - up[1] * z[0]]
    n = math.sqrt(sum(v * v for v in x))
    x = [v / n for v in x]
    y = [z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]]
    b = [[x[i], y[i], z[i]] for i in range(3)]
    return "Transform3D({}, {})".format(
        ", ".join(f(b[i][j]) for i in range(3) for j in range(3)), ", ".join(f(v) for v in eye)
    )


def col(r, g, b, a=1):
    return f"Color({f(r)}, {f(g)}, {f(b)}, {f(a)})"


ext: list[str] = []
subs: list[str] = []
nodes: list[str] = []
ext_ids: dict[str, str] = {}


def ext_res(typ, path, key):
    if key not in ext_ids:
        ext_ids[key] = key
        ext.append(f'[ext_resource type="{typ}" path="{path}" id="{key}"]')
    return key


ext_res("Script", "res://scripts/demo.gd", "script_demo")
ext_res("Script", "res://scripts/fly_camera.gd", "script_cam")
ext_res("Environment", "res://default_env.tres", "env_default")


def tex(name, kind):
    return ext_res("Texture2D", f"res://textures/{name}_{kind}.png", f"tex_{name}_{kind}")


mats: dict[str, bool] = {}


def material(
    key,
    tex_name=None,
    scale=0.5,
    albedo=(1, 1, 1),
    metallic=0.0,
    roughness=1.0,
    specular=None,
    emission=None,
    energy=1.0,
    alpha=None,
    clearcoat=None,
    normal_scale=1.0,
):
    if key in mats:
        return key
    L = [f'[sub_resource type="StandardMaterial3D" id="mat_{key}"]']
    if alpha is not None:
        L.append("transparency = 1")
        L.append(f"albedo_color = {col(*albedo, alpha)}")
    else:
        L.append(f"albedo_color = {col(*albedo)}")
    if tex_name:
        L.append('albedo_texture = ExtResource("{}")'.format(tex(tex_name, "albedo")))
        L.append('roughness_texture = ExtResource("{}")'.format(tex(tex_name, "roughness")))
        L.append("normal_enabled = true")
        if normal_scale != 1.0:
            L.append(f"normal_scale = {f(normal_scale)}")
        L.append('normal_texture = ExtResource("{}")'.format(tex(tex_name, "normal")))
        L.append(f"uv1_scale = Vector3({f(scale)}, {f(scale)}, {f(scale)})")
        L.append("uv1_triplanar = true")
        L.append("uv1_world_triplanar = true")
        L.append("texture_filter = 5")
    if metallic:
        L.append(f"metallic = {f(metallic)}")
    if specular is not None:
        L.append(f"metallic_specular = {f(specular)}")
    L.append(f"roughness = {f(roughness)}")
    if clearcoat is not None:
        L.append("clearcoat_enabled = true")
        L.append(f"clearcoat = {f(clearcoat)}")
        L.append("clearcoat_roughness = 0.05")
    if emission:
        L.append("emission_enabled = true")
        L.append(f"emission = {col(*emission)}")
        L.append(f"emission_energy_multiplier = {f(energy)}")
    subs.append("\n".join(L) + "\n")
    mats[key] = True
    return key


meshes: dict[str, bool] = {}


def mesh(typ, key, props):
    if key in meshes:
        return key
    subs.append('[sub_resource type="{}" id="mesh_{}"]\n{}\n'.format(typ, key, "\n".join(props)))
    meshes[key] = True
    return key


def box_mesh(sx, sy, sz):
    key = (f"box_{f(sx)}_{f(sy)}_{f(sz)}").replace(".", "p").replace("-", "m")
    return mesh("BoxMesh", key, [f"size = Vector3({f(sx)}, {f(sy)}, {f(sz)})"])


def add(name, typ, parent, extra=""):
    nodes.append(
        '[node name="{}" type="{}" parent="{}"]\n{}'.format(
            name, typ, parent, extra + ("\n" if extra and not extra.endswith("\n") else "")
        )
    )


def mi(name, parent, m, mat_key, pos, r=(0, 0, 0), shadow=None):
    extra = f'transform = {T(pos, r)}\nmesh = SubResource("mesh_{m}")\nsurface_material_override/0 = SubResource("mat_{mat_key}")\n'
    if shadow == "off":
        extra += "cast_shadow = 0\n"
    add(name, "MeshInstance3D", parent, extra)


def block(name, parent, size, pos, mat_key, r=(0, 0, 0), collide=False):
    m = box_mesh(*size)
    if collide:
        add(name, "StaticBody3D", parent, f"transform = {T(pos, r)}\n")
        subs.append(
            f'[sub_resource type="BoxShape3D" id="shape_{name}"]\nsize = Vector3({f(size[0])}, {f(size[1])}, {f(size[2])})\n'
        )
        add(
            "Mesh",
            "MeshInstance3D",
            parent + "/" + name if parent != "." else name,
            f'mesh = SubResource("mesh_{m}")\nsurface_material_override/0 = SubResource("mat_{mat_key}")\n',
        )
        add(
            "Collision",
            "CollisionShape3D",
            parent + "/" + name if parent != "." else name,
            f'shape = SubResource("shape_{name}")\n',
        )
    else:
        mi(name, parent, m, mat_key, pos, r)


# ---------------------------------------------------------------- materials
material("floor", "floor_tiles", 0.5, roughness=1.0)
material("brick", "brick", 0.42, roughness=1.0)
material("plaster", "plaster", 0.5, albedo=(0.96, 0.94, 0.90), roughness=1.0)
material("wood", "wood", 0.5, roughness=1.0)
material("grass", None, albedo=(0.33, 0.36, 0.22), roughness=1.0)
material("chrome", None, albedo=(0.93, 0.94, 0.96), metallic=1.0, roughness=0.06)
material("gold", None, albedo=(1.0, 0.74, 0.32), metallic=1.0, roughness=0.22)
material("ceramic", None, albedo=(0.05, 0.22, 0.62), roughness=0.12, clearcoat=1.0)
material("rubber", None, albedo=(0.75, 0.12, 0.08), roughness=0.62)
material("glass", None, albedo=(0.78, 0.9, 0.95), roughness=0.03, specular=1.0, alpha=0.22)
material("mirror_stone", None, albedo=(0.03, 0.03, 0.035), roughness=0.05, specular=1.0)
material("lamp", None, albedo=(1, 0.9, 0.7), roughness=0.4, emission=(1.0, 0.72, 0.4), energy=6.0)
material("bark", None, albedo=(0.30, 0.20, 0.12), roughness=1.0)
material("leaf", None, albedo=(0.17, 0.30, 0.11), roughness=1.0)
material("glow_green", None, albedo=(0.05, 0.2, 0.08), roughness=0.4, emission=(0.2, 1.0, 0.35), energy=3.0)

# ---------------------------------------------------------------- scene
nodes.append('[node name="Main" type="Node3D"]\nscript = ExtResource("script_demo")\n')
add("WorldEnvironment", "WorldEnvironment", ".", 'environment = ExtResource("env_default")\n')
add(
    "Sun",
    "DirectionalLight3D",
    ".",
    f"transform = {T((0, 8, 0), (-38, 42, 0))}\nlight_color = {col(1.0, 0.93, 0.80)}\nlight_energy = 1.35\nlight_angular_distance = 0.5\nshadow_enabled = true\ndirectional_shadow_max_distance = 40.0\n",
)

# ground: tiled courtyard, grass outside
add("Courtyard", "Node3D", ".")
block("Floor", "Courtyard", (14, 0.3, 14), (0, -0.15, 0), "floor", collide=True)
mi("Grass", "Courtyard", mesh("PlaneMesh", "grass", ["size = Vector2(400, 400)"]), "grass", (0, -0.31, 0))

# walls
add("Walls", "Node3D", ".")
H = 4.6
# back wall (brick) with two window openings, z = -7
block("BackPillarL", "Walls", (2.4, H, 0.5), (-5.8, H / 2, -6.75), "brick", collide=True)
block("BackPillarM", "Walls", (4.8, H, 0.5), (0, H / 2, -6.75), "brick", collide=True)
block("BackPillarR", "Walls", (2.4, H, 0.5), (5.8, H / 2, -6.75), "brick", collide=True)
for sx, nm in ((-3.5, "L"), (3.5, "R")):
    block("BackSill" + nm, "Walls", (2.2, 1.0, 0.5), (sx, 0.5, -6.75), "brick")
    block("BackHeader" + nm, "Walls", (2.2, H - 2.9, 0.5), (sx, 2.9 + (H - 2.9) / 2, -6.75), "brick")
# left wall (plaster), x = -7, with one long window slot
block("LeftWallLow", "Walls", (0.5, 1.1, 14), (-6.75, 0.55, 0), "plaster", collide=True)
block("LeftWallHigh", "Walls", (0.5, H - 3.0, 14), (-6.75, 3.0 + (H - 3.0) / 2, 0), "plaster", collide=True)
for z in (-6.2, -1.2, 3.8, 6.3):
    block(
        "LeftPost{}".format(f(z).replace("-", "m").replace(".", "_")),
        "Walls",
        (0.5, 1.9, 1.2 if abs(z) > 6 else 1.0),
        (-6.75, 2.05, z),
        "plaster",
    )
# half-height wall on the right (sun side), low brick wall
block("RightLowWall", "Walls", (0.4, 1.0, 9), (6.8, 0.5, -2.5), "brick", collide=True)

# pergola over the left half (wood): beams + slats, casts striped shadows
add("Pergola", "Node3D", ".")
for i, x in enumerate((-6.4, -3.2, 0.0)):
    block("Beam%d" % i, "Pergola", (0.22, 0.3, 13.2), (x, 3.7, 0), "wood")
for i in range(13):
    z = -6.0 + i * 1.0
    block("Slat%d" % i, "Pergola", (7.0, 0.1, 0.14), (-3.2, 3.88, z), "wood")
for i, (x, z) in enumerate(((0.0, 6.4), (0.0, -6.4), (-3.2, 6.4))):
    block("Post%d" % i, "Pergola", (0.26, 3.7, 0.26), (x, 1.85, z), "wood", collide=True)

# props
add("Props", "Node3D", ".")
# wooden table with spheres
block("TableTop", "Props", (3.2, 0.12, 1.4), (-1.2, 0.92, -1.0), "wood", collide=True)
for i, (dx, dz) in enumerate(((-1.45, -0.55), (1.45, -0.55), (-1.45, 0.55), (1.45, 0.55))):
    block("TableLeg%d" % i, "Props", (0.12, 0.86, 0.12), (-1.2 + dx, 0.43, -1.0 + dz), "wood")
sph = mesh("SphereMesh", "sphere", ["radial_segments = 64", "rings = 32", "radius = 0.28", "height = 0.56"])
mi("ChromeSphere", "Props", sph, "chrome", (-2.2, 1.28, -1.0))
mi("GoldSphere", "Props", sph, "gold", (-1.5, 1.28, -0.7))
mi("CeramicSphere", "Props", sph, "ceramic", (-0.8, 1.28, -1.1))
mi("RubberSphere", "Props", sph, "rubber", (-0.1, 1.28, -0.8))
bowl = mesh("SphereMesh", "bowl", ["radial_segments = 64", "rings = 32", "radius = 0.45", "height = 0.9"])
mi("GlassOrb", "Props", bowl, "glass", (-1.2, 1.51, -1.45))
# plaster pedestals
cyl = mesh(
    "CylinderMesh", "pedestal", ["top_radius = 0.42", "bottom_radius = 0.46", "height = 1.1", "radial_segments = 48"]
)
mi("PedestalA", "Props", cyl, "plaster", (3.0, 0.55, -3.6))
mi("PedestalB", "Props", cyl, "plaster", (4.6, 0.55, -1.2))
tor = mesh("TorusMesh", "torus", ["inner_radius = 0.22", "outer_radius = 0.42", "rings = 64", "ring_segments = 32"])
mi("GlowTorus", "Props", tor, "glow_green", (3.0, 1.4, -3.6), (70, 0, 20))
cap = mesh("CapsuleMesh", "capsule", ["radius = 0.28", "height = 1.1", "radial_segments = 48", "rings = 12"])
mi("GoldCapsule", "Props", cap, "gold", (4.6, 1.65, -1.2), (0, 0, 14))
# polished black plinth: reflects the sky and the props (screen-space reflections)
block("MirrorPlinth", "Props", (2.6, 0.18, 1.6), (3.2, 0.09, 2.4), "mirror_stone", collide=True)
mi(
    "PlinthSphere",
    "Props",
    mesh("SphereMesh", "sphere_big", ["radial_segments = 64", "rings = 32", "radius = 0.4", "height = 0.8"]),
    "chrome",
    (3.2, 0.58, 2.4),
)
# lamp under the pergola
mi(
    "LampBulb",
    "Props",
    mesh("SphereMesh", "bulb", ["radius = 0.12", "height = 0.24"]),
    "lamp",
    (-5.9, 2.6, 2.2),
    shadow="off",
)
add(
    "Lamp",
    "OmniLight3D",
    ".",
    "transform = {}\nlight_color = {}\nlight_energy = 2.2\nomni_range = 8.0\n{}".format(
        T((-5.9, 2.5, 2.2)), col(1.0, 0.72, 0.42), "shadow_enabled = true\n" if HIGH else ""
    ),
)
# columns for depth at the entrance
block("EntranceColumnL", "Props", (0.5, H, 0.5), (-6.75, H / 2, 6.75), "plaster", collide=True)

# trees in the distance give the horizon something to look at
add("Trees", "Node3D", ".")
trunk = mesh(
    "CylinderMesh", "trunk", ["top_radius = 0.28", "bottom_radius = 0.38", "height = 4.0", "radial_segments = 16"]
)
crown_a = mesh("SphereMesh", "crown_a", ["radius = 2.6", "height = 5.2", "radial_segments = 24", "rings = 12"])
crown_b = mesh("SphereMesh", "crown_b", ["radius = 1.9", "height = 3.8", "radial_segments = 24", "rings = 12"])
for i, (x, z, sc) in enumerate((
    (-24, -22, 1.2),
    (-10, -30, 1.0),
    (6, -26, 1.3),
    (22, -20, 1.1),
    (34, -6, 1.2),
    (30, 10, 0.9),
    (-30, -6, 1.1),
    (-34, 12, 1.3),
    (-20, 24, 1.0),
    (14, -38, 1.4),
)):
    mi("Trunk%d" % i, "Trees", trunk, "bark", (x, 2.0 * sc, z))
    mi("CrownA%d" % i, "Trees", crown_a, "leaf", (x, 5.2 * sc, z))
    mi("CrownB%d" % i, "Trees", crown_b, "leaf", (x + 1.2 * sc, 7.0 * sc, z - 0.6 * sc))

add(
    "Camera",
    "Camera3D",
    ".",
    f'transform = {look_at((6.6, 1.9, 7.4), (-1.2, 1.15, -1.8))}\nfov = 62.0\nphysics_interpolation_mode = 2\nscript = ExtResource("script_cam")\n',
)
add("UI", "CanvasLayer", ".")
add(
    "Info",
    "Label",
    "UI",
    f"offset_left = 16.0\noffset_top = 12.0\noffset_right = 700.0\noffset_bottom = 90.0\ntheme_override_colors/font_color = {col(1, 1, 1)}\ntheme_override_colors/font_shadow_color = {col(0, 0, 0, 0.8)}\ntheme_override_constants/shadow_offset_x = 1\ntheme_override_constants/shadow_offset_y = 1\n",
)

head = "[gd_scene format=3]\n\n" + "\n".join(ext) + "\n\n"
os.makedirs(OUT, exist_ok=True)
open(os.path.join(OUT, "main.tscn"), "w", newline="\n").write(head + "\n".join(subs) + "\n" + "\n".join(nodes))


# ---------------------------------------------------------------- environment
def env(high):
    extra = ""
    if high:
        extra = f"""ssr_enabled = true
ssr_max_steps = 96
ssao_enabled = true
ssao_radius = 1.4
ssao_intensity = 2.2
ssil_enabled = true
sdfgi_enabled = true
sdfgi_use_occlusion = true
sdfgi_min_cell_size = 0.2
volumetric_fog_enabled = true
volumetric_fog_density = 0.024
volumetric_fog_albedo = {col(0.85, 0.88, 0.95)}
volumetric_fog_gi_inject = 1.0
volumetric_fog_ambient_inject = 0.3
"""
    return f"""[gd_resource type="Environment" format=3]

[sub_resource type="ProceduralSkyMaterial" id="sky_mat"]
sky_top_color = {col(0.30, 0.50, 0.82)}
sky_horizon_color = {col(0.80, 0.84, 0.88)}
sky_curve = 0.12
ground_bottom_color = {col(0.30, 0.32, 0.24)}
ground_horizon_color = {col(0.64, 0.68, 0.66)}
ground_curve = 0.04
sun_angle_max = 28.0
sun_curve = 0.12

[sub_resource type="Sky" id="sky"]
sky_material = SubResource("sky_mat")

[resource]
background_mode = 2
sky = SubResource("sky")
ambient_light_source = 3
ambient_light_sky_contribution = 0.65
ambient_light_energy = 0.9
reflected_light_source = 2
tonemap_mode = 3
tonemap_exposure = 0.95
tonemap_white = 8.0
{extra}glow_enabled = true
glow_intensity = 0.5
glow_bloom = 0.03
glow_hdr_threshold = 1.1
fog_enabled = true
fog_light_color = {col(0.74, 0.79, 0.84)}
fog_light_energy = 1.0
fog_sun_scatter = 0.25
fog_density = 0.0022
fog_sky_affect = 0.3
adjustment_enabled = true
adjustment_contrast = 1.06
adjustment_saturation = 1.08
"""


open(os.path.join(OUT, "default_env.tres"), "w", newline="\n").write(env(HIGH))
print("ok", VARIANT)
