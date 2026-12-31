"""Cycles side of hair_compare.gd: renders the same white ribbon strands, head and reference card.

    blender -b -P blender_hair.py -- <out dir written by hair_compare.gd>

Prints the hair region luminance relative to the white card, the same boxes as the Godot script (640x640 picture).
Light: a sun with the direction of the Godot sun and a strength chosen so that the card matches Godot's raster card
(the ratio hair/card is what is compared, so the absolute strength does not matter)."""
import math
import sys

import bpy
from mathutils import Vector

out = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "/tmp/hair_compare"
SIZE = 640

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.samples = 256
scene.cycles.max_bounces = 8
scene.cycles.diffuse_bounces = 8
scene.render.resolution_x = SIZE
scene.render.resolution_y = SIZE
scene.render.image_settings.file_format = "PNG"
scene.view_settings.view_transform = "Standard"
scene.world = bpy.data.worlds.new("w")
scene.world.color = (0, 0, 0)


def diffuse(name, color):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    n = m.node_tree.nodes["Principled BSDF"]
    n.inputs["Base Color"].default_value = (*color, 1)
    n.inputs["Roughness"].default_value = 1.0
    for k in ("Specular IOR Level", "Specular"):
        if k in n.inputs:
            n.inputs[k].default_value = 0.0
    return m


# Godot is Y up, -Z forward; the OBJ import below converts with the default axes (-Z forward, Y up).
bpy.ops.wm.obj_import(filepath=out + "/strands.obj", forward_axis="NEGATIVE_Z", up_axis="Y")
hair = bpy.context.selected_objects[0]
hair.data.materials.append(diffuse("hair", (0.8, 0.8, 0.8)))

bpy.ops.mesh.primitive_uv_sphere_add(radius=0.1, segments=64, ring_count=32, location=(0, 0, 0))
head = bpy.context.object
head.data.materials.append(diffuse("skin", (0.5, 0.35, 0.3)))
bpy.ops.object.shade_smooth()

# Godot (x, y, z) -> Blender (x, -z, y), the same conversion the OBJ import applies.
def g2b(v):
    return Vector((v[0], -v[2], v[1]))


bpy.ops.mesh.primitive_plane_add(size=0.12, location=g2b((0.22, -0.1, 0.05)))
card = bpy.context.object
card.data.materials.append(diffuse("card", (0.8, 0.8, 0.8)))
card_normal = g2b((math.sin(math.radians(-30)), 0, math.cos(math.radians(-30))))  # quad faces +Z, turned -30 degrees about Y
card.rotation_mode = "QUATERNION"
card.rotation_quaternion = Vector((0, 0, 1)).rotation_difference(card_normal)

bpy.ops.object.light_add(type="SUN")
sun = bpy.context.object
sun_dir = g2b((-0.3214, -0.7660, -0.5568))  # direction the Godot sun shines (rotation -50, 30, 0 degrees)
sun.rotation_mode = "QUATERNION"
sun.rotation_quaternion = Vector((0, 0, -1)).rotation_difference(sun_dir)
sun.data.energy = 3.0

bpy.ops.object.camera_add(location=g2b((0.1, 0.1, 1.0)))
cam = bpy.context.object
cam.data.angle = math.radians(30.0)
target = bpy.data.objects.new("t", None)
scene.collection.objects.link(target)
target.location = g2b((0.1, 0, 0))
c = cam.constraints.new("TRACK_TO")
c.target = target
c.track_axis = "TRACK_NEGATIVE_Z"
c.up_axis = "UP_Y"
scene.camera = cam

scene.render.filepath = out + "/cycles.png"
bpy.ops.render.render(write_still=True)

img = bpy.data.images.load(out + "/cycles.png")
px = img.pixels[:]


def lum(x0, y0, w, h):
    s = 0.0
    n = 0
    for y in range(y0, y0 + h):
        for x in range(x0, x0 + w):
            i = ((SIZE - 1 - y) * SIZE + x) * 4
            r, g, b = (max(v, 0.0) for v in px[i:i + 3])
            s += 0.2126 * r + 0.7152 * g + 0.0722 * b
            n += 1
    return s / max(n, 1)


hair_l = lum(SIZE * 3 // 10, SIZE * 12 // 100, SIZE * 25 // 100, SIZE * 25 // 100)
card_l = lum(SIZE * 80 // 100, SIZE * 60 // 100, SIZE * 8 // 100, SIZE * 8 // 100)
print("cycles  hair %.4f  card %.4f  hair/card %.3f" % (hair_l, card_l, hair_l / max(card_l, 1e-4)))
