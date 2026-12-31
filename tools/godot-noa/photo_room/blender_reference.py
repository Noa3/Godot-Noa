#!/usr/bin/env python3
"""Render scene.json with Blender Cycles: the reference for the Foto-Raum comparison.

Run with a Python that has the `bpy` module (pip install bpy), not inside the Blender window:

    python3 blender_reference.py --assets <assets folder> --out reference.png [--samples 256] [--look]
    python3 blender_reference.py --calibrate     # prints the pixel value of a white plane lit by the sun

The result is an 8-bit sRGB PNG with the "Standard" view transform (no tone mapping, clipped at 1), the same as the
Godot runs with the linear tonemapper, so both can be compared pixel by pixel. With --look the view transform is AgX,
as in the photo look, for the side-by-side picture only (not for the numbers).
"""

import argparse
import json
import math
import os
import sys

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))


def to_blender(v):
    """Godot axes (x, y up, z toward the camera) to Blender axes (x, y into the scene, z up)."""
    return Vector((v[0], -v[2], v[1]))


def look_rotation(direction):
    return direction.to_track_quat("-Z", "Y").to_euler()


def make_material(name, spec, assets):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    bsdf = nodes["Principled BSDF"]
    tint = spec.get("tint", [1, 1, 1])
    if "poly_haven" in spec:
        asset = spec["poly_haven"]
        coords = nodes.new("ShaderNodeTexCoord")
        mapping = nodes.new("ShaderNodeMapping")
        scale = 1.0 / spec["tile_metres"]
        mapping.inputs["Scale"].default_value = (scale, scale, scale)
        links.new(coords.outputs["Object"], mapping.inputs["Vector"])
        diff = nodes.new("ShaderNodeTexImage")
        diff.image = bpy.data.images.load(os.path.join(assets, f"{asset}_diff_1k.jpg"))
        diff.image.colorspace_settings.name = "sRGB"
        diff.projection = "BOX"
        diff.projection_blend = 0.05
        links.new(mapping.outputs["Vector"], diff.inputs["Vector"])
        rough = nodes.new("ShaderNodeTexImage")
        rough.image = bpy.data.images.load(os.path.join(assets, f"{asset}_rough_1k.jpg"))
        rough.image.colorspace_settings.name = "Non-Color"
        rough.projection = "BOX"
        rough.projection_blend = 0.05
        links.new(mapping.outputs["Vector"], rough.inputs["Vector"])
        multiply = nodes.new("ShaderNodeMix")
        multiply.data_type = "RGBA"
        multiply.blend_type = "MULTIPLY"
        multiply.inputs[0].default_value = 1.0
        # The Mix node has a float, a vector and a colour version of A and B: use the colour sockets by index.
        multiply.inputs[7].default_value = (tint[0], tint[1], tint[2], 1.0)
        links.new(diff.outputs["Color"], multiply.inputs[6])
        links.new(multiply.outputs[2], bsdf.inputs["Base Color"])
        scale_node = nodes.new("ShaderNodeMath")
        scale_node.operation = "MULTIPLY"
        scale_node.inputs[1].default_value = spec.get("roughness_scale", 1.0)
        scale_node.use_clamp = True
        links.new(rough.outputs["Color"], scale_node.inputs[0])
        links.new(scale_node.outputs["Value"], bsdf.inputs["Roughness"])
    else:
        c = spec["color"]
        bsdf.inputs["Base Color"].default_value = (c[0], c[1], c[2], 1.0)
        bsdf.inputs["Roughness"].default_value = spec["roughness"]
        bsdf.inputs["Metallic"].default_value = spec.get("metallic", 0.0)
    # Godot's default specular for dielectrics is 0.5 (F0 = 4 %), Principled's IOR 1.5 is the same 4 %.
    bsdf.inputs["Specular IOR Level"].default_value = 0.5
    return mat


def add_box(name, center, size, mat):
    c, s = to_blender(center), to_blender(size)
    hx, hy, hz = abs(s.x) / 2, abs(s.y) / 2, abs(s.z) / 2
    verts = []
    for dx in (-1, 1):
        for dy in (-1, 1):
            for dz in (-1, 1):
                verts.append((c.x + dx * hx, c.y + dy * hy, c.z + dz * hz))
    # The vertex index has the bits x = 4, y = 2, z = 1. The corner order of each face may be wrong, so the normals are made consistent below.
    faces = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    import bmesh  # after bpy, or Blender's bmesh module is not found

    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    mesh.polygons.foreach_set("use_smooth", [False] * len(mesh.polygons))
    obj = bpy.data.objects.new(name, mesh)
    obj.data.materials.append(mat)
    bpy.context.collection.objects.link(obj)
    return obj


def add_sphere(name, center, radius, mat):
    bpy.ops.mesh.primitive_uv_sphere_add(radius=radius, location=to_blender(center), segments=96, ring_count=48)
    obj = bpy.context.active_object
    obj.name = name
    bpy.ops.object.shade_smooth()
    obj.data.materials.append(mat)
    return obj


def setup_render(scene, samples, look):
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 12
    scene.cycles.diffuse_bounces = 8
    scene.cycles.glossy_bounces = 8
    scene.cycles.transmission_bounces = 4
    scene.cycles.sample_clamp_indirect = 0.0
    scene.display_settings.display_device = "sRGB"
    scene.view_settings.view_transform = "AgX" if look else "Standard"
    scene.view_settings.look = "None"
    scene.view_settings.exposure = 0.0
    scene.view_settings.gamma = 1.0
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.render.image_settings.color_depth = "8"


def build_scene(spec, assets, samples, look, out):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    setup_render(scene, samples, look)
    scene.render.resolution_x = spec["image"]["width"]
    scene.render.resolution_y = spec["image"]["height"]
    scene.render.resolution_percentage = 100

    world = bpy.data.worlds.new("sky")
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    c = spec["sky"]["color"]
    bg.inputs["Color"].default_value = (c[0], c[1], c[2], 1.0)
    bg.inputs["Strength"].default_value = spec["sky"]["energy"]
    scene.world = world

    materials = {n: make_material(n, m, assets) for n, m in spec["materials"].items()}
    for b in spec["boxes"]:
        add_box(b["name"], b["center"], b["size"], materials[b["material"]])
    for s in spec["spheres"]:
        add_sphere(s["name"], s["center"], s["radius"], materials[s["material"]])

    sun_spec = spec["sun"]
    sun = bpy.data.lights.new("sun", "SUN")
    sun.energy = sun_spec["energy"] * SUN_UNITS
    sun.color = tuple(sun_spec["color"])
    sun.angle = math.radians(sun_spec["angle_degrees"])
    sun_obj = bpy.data.objects.new("sun", sun)
    sun_obj.rotation_euler = look_rotation(to_blender(sun_spec["direction"]).normalized())
    bpy.context.collection.objects.link(sun_obj)

    cam_spec = spec["camera"]
    cam = bpy.data.cameras.new("cam")
    cam.sensor_fit = "VERTICAL"
    cam.angle = math.radians(cam_spec["fov_vertical_degrees"])
    cam.clip_start = 0.05
    cam.clip_end = 5000.0
    cam_obj = bpy.data.objects.new("cam", cam)
    cam_obj.location = to_blender(cam_spec["position"])
    cam_obj.rotation_euler = look_rotation((to_blender(cam_spec["look_at"]) - cam_obj.location).normalized())
    bpy.context.collection.objects.link(cam_obj)
    scene.camera = cam_obj
    scene.render.filepath = out


# Blender sun strength 1 lights a white plane to 1/pi (measured with --calibrate, 0.3178), a Godot light_energy of 1 lights it
# to 0.9645 (measured with main.gd --calibrate, 8-bit PNG, so +-0.002). Scene energy E in Godot = E * SUN_UNITS in Blender.
SUN_UNITS = 0.9645 / 0.3178


def calibrate(samples):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    setup_render(scene, samples, False)
    scene.render.resolution_x = scene.render.resolution_y = 64
    world = bpy.data.worlds.new("black")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.0
    scene.world = world
    mat = bpy.data.materials.new("white")
    mat.use_nodes = True
    mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (1, 1, 1, 1)
    mat.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 1.0
    mat.node_tree.nodes["Principled BSDF"].inputs["Specular IOR Level"].default_value = 0.0
    bpy.ops.mesh.primitive_plane_add(size=10)
    bpy.context.active_object.data.materials.append(mat)
    sun = bpy.data.lights.new("sun", "SUN")
    sun.energy = 1.0
    sun_obj = bpy.data.objects.new("sun", sun)
    sun_obj.rotation_euler = (0, 0, 0)  # shines straight down on the plane
    bpy.context.collection.objects.link(sun_obj)
    cam = bpy.data.cameras.new("cam")
    cam_obj = bpy.data.objects.new("cam", cam)
    cam_obj.location = (0, 0, 3)
    bpy.context.collection.objects.link(cam_obj)
    scene.camera = cam_obj
    scene.render.filepath = "/tmp/photo_room_calibrate.png"
    bpy.ops.render.render(write_still=True)
    import numpy as np
    from PIL import Image

    px = np.asarray(Image.open(scene.render.filepath).convert("RGB"), dtype=np.float64) / 255.0
    center = px[24:40, 24:40].mean()
    linear = ((center + 0.055) / 1.055) ** 2.4 if center > 0.04045 else center / 12.92
    print(f"white plane, sun strength 1.0 -> pixel {center:.4f} (sRGB), {linear:.4f} (linear)")


def main():
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else sys.argv[1:]
    p = argparse.ArgumentParser()
    p.add_argument("--assets")
    p.add_argument("--out")
    p.add_argument("--samples", type=int, default=256)
    p.add_argument("--look", action="store_true")
    p.add_argument("--calibrate", action="store_true")
    p.add_argument("--scene", default=os.path.join(HERE, "scene.json"))
    args = p.parse_args(argv)
    if args.calibrate:
        calibrate(32)
        return
    if not args.assets or not args.out:
        p.error("--assets and --out are needed")
    with open(args.scene) as f:
        spec = json.load(f)
    build_scene(spec, os.path.abspath(args.assets), args.samples, args.look, os.path.abspath(args.out))
    bpy.ops.render.render(write_still=True)
    print("wrote", args.out)


if __name__ == "__main__":
    main()
