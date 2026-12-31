# ruff: noqa: UP031
"""Small helpers to write .tscn files from Python (used by the genre starter generators)."""

import math

ext: list[str] = []
subs: list[str] = []
nodes: list[str] = []
_ext_ids: dict[str, bool] = {}
_mats: dict[str, bool] = {}
_meshes: dict[str, bool] = {}


def f(x):
    s = (f"{x:.5f}").rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def _rot(rx, ry, rz):
    rx, ry, rz = [math.radians(a) for a in (rx, ry, rz)]
    cx, sx, cy, sy, cz, sz = math.cos(rx), math.sin(rx), math.cos(ry), math.sin(ry), math.cos(rz), math.sin(rz)
    Rx = [[1, 0, 0], [0, cx, -sx], [0, sx, cx]]
    Ry = [[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]]
    Rz = [[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]]

    def mul(a, b):
        return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]

    return mul(mul(Ry, Rx), Rz)


def T(o, r=(0, 0, 0), sc=(1, 1, 1)):
    b = _rot(*r)
    return "Transform3D({}, {})".format(
        ", ".join(f(b[i][j] * sc[j]) for i in range(3) for j in range(3)), ", ".join(f(v) for v in o)
    )


def col(r, g, b, a=1):
    return f"Color({f(r)}, {f(g)}, {f(b)}, {f(a)})"


def ext_res(typ, path, key):
    if key not in _ext_ids:
        _ext_ids[key] = True
        ext.append(f'[ext_resource type="{typ}" path="{path}" id="{key}"]')
    return key


def script(name):
    return ext_res("Script", f"res://scripts/{name}.gd", "script_" + name)


def tex(name, kind):
    return ext_res("Texture2D", f"res://textures/{name}_{kind}.png", f"tex_{name}_{kind}")


def material(key, tex_name=None, scale=0.5, albedo=(1, 1, 1), metallic=0.0, roughness=1.0, emission=None, energy=1.0):
    if key in _mats:
        return key
    L = [f'[sub_resource type="StandardMaterial3D" id="mat_{key}"]', f"albedo_color = {col(*albedo)}"]
    if tex_name:
        L.append('albedo_texture = ExtResource("{}")'.format(tex(tex_name, "albedo")))
        L.append('roughness_texture = ExtResource("{}")'.format(tex(tex_name, "roughness")))
        L.append("normal_enabled = true")
        L.append('normal_texture = ExtResource("{}")'.format(tex(tex_name, "normal")))
        L.append(f"uv1_scale = Vector3({f(scale)}, {f(scale)}, {f(scale)})")
        L.append("uv1_triplanar = true")
        L.append("uv1_world_triplanar = true")
        L.append("texture_filter = 5")
    if metallic:
        L.append(f"metallic = {f(metallic)}")
    L.append(f"roughness = {f(roughness)}")
    if emission:
        L.append("emission_enabled = true")
        L.append(f"emission = {col(*emission)}")
        L.append(f"emission_energy_multiplier = {f(energy)}")
    subs.append("\n".join(L) + "\n")
    _mats[key] = True
    return key


def mesh(typ, key, props):
    if key not in _meshes:
        subs.append('[sub_resource type="{}" id="mesh_{}"]\n{}\n'.format(typ, key, "\n".join(props)))
        _meshes[key] = True
    return key


def sub(typ, key, props):
    """Any other sub resource (shapes and so on). Returns the id."""
    if key not in _meshes:
        subs.append('[sub_resource type="{}" id="{}"]\n{}\n'.format(typ, key, "\n".join(props)))
        _meshes[key] = True
    return key


def box_mesh(sx, sy, sz):
    key = (f"box_{f(sx)}_{f(sy)}_{f(sz)}").replace(".", "p").replace("-", "m")
    return mesh("BoxMesh", key, [f"size = Vector3({f(sx)}, {f(sy)}, {f(sz)})"])


def add(name, typ, parent, extra="", groups=None):
    head = f'[node name="{name}" type="{typ}" parent="{parent}"'
    if groups:
        head += " groups=[" + ", ".join(f'"{g}"' for g in groups) + "]"
    nodes.append(head + "]\n" + extra + ("\n" if extra and not extra.endswith("\n") else ""))


def mi(name, parent, m, mat_key, pos, r=(0, 0, 0), shadow=None, sc=(1, 1, 1)):
    extra = f'transform = {T(pos, r, sc)}\nmesh = SubResource("mesh_{m}")\nsurface_material_override/0 = SubResource("mat_{mat_key}")\n'
    if shadow == "off":
        extra += "cast_shadow = 0\n"
    add(name, "MeshInstance3D", parent, extra)


def block(name, parent, size, pos, mat_key, r=(0, 0, 0), collide=False):
    """A box. With collide=True it is a StaticBody3D with a mesh and a collision shape."""
    m = box_mesh(*size)
    if not collide:
        mi(name, parent, m, mat_key, pos, r)
        return
    path = parent + "/" + name if parent != "." else name
    add(name, "StaticBody3D", parent, f"transform = {T(pos, r)}\n")
    shape = sub("BoxShape3D", "shape_" + name, [f"size = Vector3({f(size[0])}, {f(size[1])}, {f(size[2])})"])
    add(
        "Mesh",
        "MeshInstance3D",
        path,
        f'mesh = SubResource("mesh_{m}")\nsurface_material_override/0 = SubResource("mat_{mat_key}")\n',
    )
    add("Collision", "CollisionShape3D", path, f'shape = SubResource("{shape}")\n')


def environment_tres():
    """The same sky, fog and effects as the 3d_high template."""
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
ssr_enabled = true
ssr_max_steps = 96
ssao_enabled = true
ssao_radius = 1.4
ssao_intensity = 2.2
ssil_enabled = true
sdfgi_enabled = true
sdfgi_use_occlusion = true
sdfgi_min_cell_size = 0.4
volumetric_fog_enabled = true
volumetric_fog_density = 0.005
volumetric_fog_albedo = {col(1.0, 0.97, 0.92)}
volumetric_fog_anisotropy = 0.75
volumetric_fog_length = 48.0
volumetric_fog_sky_affect = 0.0
volumetric_fog_gi_inject = 0.5
volumetric_fog_ambient_inject = 0.0
glow_enabled = true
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


def write_scene(path):
    head = "[gd_scene format=3]\n\n" + "\n".join(ext) + "\n\n"
    with open(path, "w", newline="\n") as fh:
        fh.write(head + "\n".join(subs) + "\n" + "\n".join(nodes))
