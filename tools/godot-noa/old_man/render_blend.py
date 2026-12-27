"""Quick Cycles (CPU) check render of oldman_geometry.blend with placeholder materials.
Usage: python render_blend.py -- <blend> <out.png> [--shape name=value ...] [--res W H] [--samples N] [--cam front|three|eye]"""
import math, os, sys
sys.path.insert(0, os.path.dirname(__file__))
import bpy
import numpy as np
from mathutils import Vector
import blender_common as bc

argv = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.open_mainfile(filepath=argv[0])
out = argv[1]
res = (700, 880)
samples = 32
cam_mode = "front"
shapes = {}
i = 2
while i < len(argv):
    if argv[i] == "--shape": k, v = argv[i + 1].split("="); shapes[k] = float(v); i += 2
    elif argv[i] == "--res": res = (int(argv[i + 1]), int(argv[i + 2])); i += 3
    elif argv[i] == "--samples": samples = int(argv[i + 1]); i += 2
    elif argv[i] == "--cam": cam_mode = argv[i + 1]; i += 2
    else: i += 1
head = bpy.data.objects["Head"]
for k, v in shapes.items(): head.data.shape_keys.key_blocks[k].value = v

def mat(name, col, rough=0.5, sss=0.0, sss_col=None, coat=0.0):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*col, 1); b.inputs["Roughness"].default_value = rough
    if sss:
        b.inputs["Subsurface Weight"].default_value = sss
        b.inputs["Subsurface Radius"].default_value = (1.0, 0.5, 0.32)
        b.inputs["Subsurface Scale"].default_value = 0.004
    if coat: b.inputs["Coat Weight"].default_value = coat
    return m
tex_dir = None
if "--tex" in argv: tex_dir = argv[argv.index("--tex") + 1]
def skin_with_textures(d):
    import json
    info = json.load(open(os.path.join(d, "skin_info.json")))
    m = bpy.data.materials.new("skin"); m.use_nodes = True
    nt = m.node_tree; b = nt.nodes["Principled BSDF"]
    def img(name, cs):
        t = nt.nodes.new("ShaderNodeTexImage"); t.image = bpy.data.images.load(os.path.join(d, name)); t.image.colorspace_settings.name = cs
        t.interpolation = "Cubic"; return t
    a = img("skin_albedo.png", "sRGB"); base_out = a.outputs["Color"]
    if os.path.exists(os.path.join(d, "skin_veins.png")):
        # same layer as SkinMaterial v2: veins absorb red (cool shade), capillaries redden
        vm = img("skin_veins.png", "Non-Color"); vsep = nt.nodes.new("ShaderNodeSeparateColor"); nt.links.new(vm.outputs["Color"], vsep.inputs["Color"])
        for ch, col, k in (("Red", (0.62, 0.74, 0.80, 1), 0.8), ("Green", (1.0, 0.62, 0.62, 1), 0.7)):
            mx = nt.nodes.new("ShaderNodeMix"); mx.data_type = "RGBA"; mx.blend_type = "MULTIPLY"
            sc_ = nt.nodes.new("ShaderNodeMath"); sc_.operation = "MULTIPLY"; sc_.inputs[1].default_value = k
            nt.links.new(vsep.outputs[ch], sc_.inputs[0]); nt.links.new(sc_.outputs[0], mx.inputs[0])
            nt.links.new(base_out, mx.inputs[6]); mx.inputs[7].default_value = col; base_out = mx.outputs[2]
    nt.links.new(base_out, b.inputs["Base Color"])
    r = img("skin_roughness.png", "Non-Color"); nt.links.new(r.outputs["Color"], b.inputs["Roughness"])
    nm = img("skin_normal.png", "Non-Color"); nmn = nt.nodes.new("ShaderNodeNormalMap"); nmn.inputs["Strength"].default_value = 1.0
    nt.links.new(nm.outputs["Color"], nmn.inputs["Color"])
    uvn = nt.nodes.new("ShaderNodeUVMap"); mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (info["detail_scale"], info["detail_scale"], 1)
    nt.links.new(uvn.outputs["UV"], mp.inputs["Vector"])
    def tile(name):
        h_ = img(name, "Non-Color"); h_.interpolation = "Linear"; h_.extension = "REPEAT"; nt.links.new(mp.outputs["Vector"], h_.inputs["Vector"]); return h_
    if os.path.exists(os.path.join(d, "skin_region.png")):
        # three pore tiles (cheek, nose, forehead) blended by the region map
        reg = img("skin_region.png", "Non-Color"); reg.interpolation = "Linear"
        nt.links.new(uvn.outputs["UV"], reg.inputs["Vector"])
        sep = nt.nodes.new("ShaderNodeSeparateColor"); nt.links.new(reg.outputs["Color"], sep.inputs["Color"])
        acc = None
        for name, ch in (("skin_detail_height_nose.png", "Red"), ("skin_detail_height_fore.png", "Green"), ("skin_detail_height.png", "Blue")):
            hn = tile(name); mu = nt.nodes.new("ShaderNodeMath"); mu.operation = "MULTIPLY"
            nt.links.new(hn.outputs["Color"], mu.inputs[0]); nt.links.new(sep.outputs[ch], mu.inputs[1])
            if acc is None: acc = mu
            else:
                ad = nt.nodes.new("ShaderNodeMath"); ad.operation = "ADD"
                nt.links.new(acc.outputs[0], ad.inputs[0]); nt.links.new(mu.outputs[0], ad.inputs[1]); acc = ad
        dh = acc
    else:
        dh = tile("skin_detail_height.png")
    bump = nt.nodes.new("ShaderNodeBump"); bump.inputs["Distance"].default_value = 0.00024; bump.inputs["Strength"].default_value = 1.0
    nt.links.new(dh.outputs["Color" if dh.bl_idname == "ShaderNodeTexImage" else "Value"], bump.inputs["Height"]); nt.links.new(nmn.outputs["Normal"], bump.inputs["Normal"])
    nt.links.new((nmn if "--nodetail" in argv else bump).outputs["Normal"], b.inputs["Normal"])   # --nodetail: baked normal map only (diagnosis)
    b.inputs["Subsurface Weight"].default_value = 0.0 if "--nosss" in argv else 0.7
    if os.path.exists(os.path.join(d, "skin_sss.png")) and "--nosss" not in argv:
        # the same per-region scattering mask the engine uses (thin lids and the eye corners scatter little)
        sm = img("skin_sss.png", "Non-Color"); mu_ = nt.nodes.new("ShaderNodeMath"); mu_.operation = "MULTIPLY"; mu_.inputs[1].default_value = 0.42
        nt.links.new(sm.outputs["Color"], mu_.inputs[0]); nt.links.new(mu_.outputs[0], b.inputs["Subsurface Weight"])
    b.inputs["Subsurface Radius"].default_value = (1.0, 0.62, 0.42)
    b.inputs["Subsurface Scale"].default_value = 0.004
    b.inputs["Specular IOR Level"].default_value = 0.5
    return m
skin = mat("clay", (0.62, 0.62, 0.62), 0.7, 0.0) if "--clay" in argv else skin_with_textures(tex_dir) if tex_dir else mat("skin", (0.52, 0.30, 0.22), 0.45, 0.6)
def eye_mat(d):
    m = bpy.data.materials.new("eye"); m.use_nodes = True; nt = m.node_tree; b = nt.nodes["Principled BSDF"]
    def img(name, cs):
        t = nt.nodes.new("ShaderNodeTexImage"); t.image = bpy.data.images.load(os.path.join(d, name)); t.image.colorspace_settings.name = cs; return t
    uv = nt.nodes.new("ShaderNodeUVMap")
    ir = 0.2034
    mp = nt.nodes.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (1 / (2 * ir), 1 / (2 * ir), 1); mp.inputs["Location"].default_value = (0.5 - 0.5 / (2 * ir), 0.5 - 0.5 / (2 * ir), 0)
    nt.links.new(uv.outputs["UV"], mp.inputs["Vector"])
    it = img("eye_iris_pupil.png", "sRGB"); it.extension = "EXTEND"; nt.links.new(mp.outputs["Vector"], it.inputs["Vector"])
    sc = img("eye_sclera.png", "sRGB"); mp2 = nt.nodes.new("ShaderNodeMapping"); mp2.inputs["Scale"].default_value = (4, 4, 1)
    nt.links.new(uv.outputs["UV"], mp2.inputs["Vector"]); nt.links.new(mp2.outputs["Vector"], sc.inputs["Vector"])
    sep = nt.nodes.new("ShaderNodeSeparateXYZ"); vm = nt.nodes.new("ShaderNodeVectorMath"); vm.operation = "DISTANCE"
    vm.inputs[1].default_value = (0.5, 0.5, 0); nt.links.new(uv.outputs["UV"], vm.inputs[0])
    ramp = nt.nodes.new("ShaderNodeMapRange"); ramp.inputs["From Min"].default_value = ir * 1.02; ramp.inputs["From Max"].default_value = ir * 0.96
    nt.links.new(vm.outputs["Value"], ramp.inputs["Value"])
    mix = nt.nodes.new("ShaderNodeMix"); mix.data_type = "RGBA"
    sh = img("eye_sclera_shade.png", "Non-Color") if os.path.exists(os.path.join(d, "eye_sclera_shade.png")) else None
    if sh is not None:   # darker towards the corners and under the upper lid, redder in the corners (planar UV, no tiling)
        nt.links.new(uv.outputs["UV"], sh.inputs["Vector"])
        scm = nt.nodes.new("ShaderNodeMix"); scm.data_type = "RGBA"; scm.blend_type = "MULTIPLY"; scm.inputs["Factor"].default_value = 1.0
        nt.links.new(sc.outputs["Color"], scm.inputs["A"]); nt.links.new(sh.outputs["Color"], scm.inputs["B"]); sc_out = scm.outputs["Result"]
    else:
        sc_out = sc.outputs["Color"]
    nt.links.new(ramp.outputs["Result"], mix.inputs["Factor"]); nt.links.new(sc_out, mix.inputs["A"]); nt.links.new(it.outputs["Color"], mix.inputs["B"])
    nt.links.new(mix.outputs["Result"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.25
    b.inputs["Coat Weight"].default_value = 1.0; b.inputs["Coat Roughness"].default_value = 0.02; b.inputs["Coat IOR"].default_value = 1.38
    b.inputs["Subsurface Weight"].default_value = 0.0
    return m
def hair_mat(vc=True):
    m = bpy.data.materials.new("hair"); m.use_nodes = True; nt = m.node_tree; b = nt.nodes["Principled BSDF"]
    if vc:
        a = nt.nodes.new("ShaderNodeVertexColor"); a.layer_name = "Col"; nt.links.new(a.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Base Color"].default_value = (0.62, 0.61, 0.60, 1); b.inputs["Roughness"].default_value = 0.55
    b.inputs["Specular IOR Level"].default_value = 0.2
    return m
for o in bpy.data.objects:
    if o.type != "MESH": continue
    o.data.materials.clear()
    n = o.name
    if n.startswith("Head"): o.data.materials.append(skin)
    elif n.startswith("Eye"): o.data.materials.append(eye_mat(tex_dir) if tex_dir else mat("eye", (0.8, 0.78, 0.74), 0.2, coat=1.0))
    elif n == "Shirt":
        cm = mat("cloth", (0.17, 0.15, 0.13), 0.9)
        cn = cm.node_tree; cb = cn.nodes["Principled BSDF"]
        cb.inputs["Sheen Weight"].default_value = 0.15; cb.inputs["Sheen Roughness"].default_value = 0.5
        if tex_dir and os.path.exists(os.path.join(tex_dir, "cloth_albedo.png")):
            uvn = cn.nodes.new("ShaderNodeUVMap"); mpn = cn.nodes.new("ShaderNodeMapping"); mpn.inputs["Scale"].default_value = (50, 50, 1)
            cn.links.new(uvn.outputs["UV"], mpn.inputs["Vector"])
            def cimg(name, cs):
                t = cn.nodes.new("ShaderNodeTexImage"); t.image = bpy.data.images.load(os.path.join(tex_dir, name)); t.image.colorspace_settings.name = cs
                cn.links.new(mpn.outputs["Vector"], t.inputs["Vector"]); return t
            ta = cimg("cloth_albedo.png", "sRGB"); tn = cimg("cloth_normal.png", "Non-Color")
            mx = cn.nodes.new("ShaderNodeMix"); mx.data_type = "RGBA"; mx.blend_type = "MULTIPLY"; mx.inputs[0].default_value = 1.0
            mx.inputs[6].default_value = (0.17, 0.15, 0.13, 1.0)
            cn.links.new(ta.outputs["Color"], mx.inputs[7]); cn.links.new(mx.outputs[2], cb.inputs["Base Color"])
            nmn2 = cn.nodes.new("ShaderNodeNormalMap"); nmn2.inputs["Strength"].default_value = 0.8
            cn.links.new(tn.outputs["Color"], nmn2.inputs["Color"]); cn.links.new(nmn2.outputs["Normal"], cb.inputs["Normal"])
        o.data.materials.append(cm)
    elif n.startswith("Caruncle"): o.data.materials.append(mat("caruncle", (0.50, 0.25, 0.23), 0.22, sss=0.4, sss_col=(0.8, 0.2, 0.1), coat=0.5))
    elif n.startswith("LidRim"): o.data.materials.append(mat("lidrim", (0.40, 0.21, 0.18), 0.9))
    elif n.startswith("WetLine"): o.data.materials.append(mat("wetline", (0.50, 0.30, 0.28), 0.05, coat=1.0))
    elif n.startswith("TearLine"): o.data.materials.append(mat("wet", (0.36, 0.22, 0.20), 0.15, coat=0.2))
    elif n == "Lashes":
        lm = hair_mat(False); lm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.16, 0.14, 0.13, 1); o.data.materials.append(lm)
    elif n in ("Brows", "Hair", "Beard"): o.data.materials.append(hair_mat(True))
    elif n.startswith("Teeth"): o.data.materials.append(mat("teeth", (0.62, 0.55, 0.40), 0.3))
    else: o.data.materials.append(mat("pink", (0.35, 0.08, 0.07), 0.4))
sc = bpy.context.scene
sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.samples = samples; sc.cycles.use_denoising = True; sc.view_settings.view_transform = "AgX" if False else "Filmic" if False else "Standard"
sc.render.resolution_x, sc.render.resolution_y = res
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[1].default_value = 0.35
c = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(c); sc.camera = c
top = max(v.co.z for v in head.data.vertices)
ctr = Vector((0, 0, top - 0.115))
dist, lens, yaw = 1.1, 85, 0
if cam_mode == "three": yaw = 30
if cam_mode == "side": yaw = 90
if cam_mode == "ear": yaw, dist, lens = 90, 0.45, 100
if cam_mode == "eye": dist, lens, ctr = 0.6, 100, Vector((0.03, 0, top - 0.115 + 0.0))
CLOSE = {"eyeclose": ((0.033, -0.123, 0.7845), 75, 0.16), "eyeclose2": ((-0.033, -0.123, 0.7845), -75, 0.16), "eyefront": ((0.033, -0.123, 0.7845), 10, 0.16), "eyeside": ((0.033, -0.130, 0.785), 70), "eyeside2": ((-0.033, -0.130, 0.785), -70), "collar": ((0.0, -0.10, 0.575), 0), "mouth": ((0.0, -0.14, 0.700), 0), "cheek": ((0.045, -0.10, 0.735), 0), "nose": ((0.0, -0.14, 0.75), 0), "temple": ((-0.065, -0.075, 0.80), -40)}
if cam_mode in CLOSE:
    ctr, yaw = Vector(CLOSE[cam_mode][0]), CLOSE[cam_mode][1]; dist, lens = (CLOSE[cam_mode][2] if len(CLOSE[cam_mode]) > 2 else 0.5), 100
c.data.lens = lens
if cam_mode in ("video", "videothree"):
    # same framing as the Godot project: vertical fov 16 degrees, 1.0 m away, looking at (0, 0.80, 0.05) in glTF space
    c.data.sensor_fit = "VERTICAL"; c.data.sensor_height = 24.0; c.data.lens = 12.0 / math.tan(math.radians(8.5))
    ctr = Vector((0, -0.05, 0.785)); dist = 1.0; yaw = 28 if cam_mode == "videothree" else 0
a = math.radians(yaw)
c.location = ctr + Vector((math.sin(a) * dist, -math.cos(a) * dist, 0)); bc.look_at(c, ctr)
if "--hideeye" in argv:
    for o in bpy.data.objects:
        if o.name.startswith("Eye_"): o.hide_render = True
if "--nohair" in argv:
    for o in bpy.data.objects:
        if o.name in ("Brows", "Lashes", "Hair", "Beard"): o.hide_render = True
LIGHTS = (((-0.6, -0.8, 0.5), 45, 0.8), ((0.9, -0.5, 0.1), 12, 0.8), ((0.0, 0.9, 0.4), 30, 0.5))
if "--portrait" in argv:
    # low-key: one softbox high left, a thin hair light behind
    LIGHTS = (((-0.75, -0.85, 0.42), 16, 0.45), ((0.9, -0.7, -0.1), 0.3, 0.6), ((-0.5, 0.8, 0.4), 14, 0.4))
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.01
if "--softlight" in argv:
    # larger, softer key a little higher, weak frontal fill, thin back light
    LIGHTS = (((-0.70, -0.85, 0.62), 40, 0.95), ((0.55, -1.0, 0.10), 2.2, 1.1), ((-0.5, 0.8, 0.4), 14, 0.4))
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.01
if cam_mode == "portrait":
    c.data.sensor_fit = "VERTICAL"; c.data.sensor_height = 24.0; c.data.lens = 12.0 / math.tan(math.radians(7.0))
    ctr = Vector((0, -0.05, 0.775)); c.location = ctr + Vector((0, -1.0, 0)); bc.look_at(c, ctr)
for pos, e, sz in LIGHTS:
    ld = bpy.data.lights.new("k", "AREA"); ld.energy = e; ld.size = sz
    lo = bpy.data.objects.new("k", ld); sc.collection.objects.link(lo)
    lo.location = ctr + Vector(pos); bc.look_at(lo, ctr)
sc.render.filepath = out
bpy.ops.render.render(write_still=True)
