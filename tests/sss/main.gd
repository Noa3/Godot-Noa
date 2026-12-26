extends Node3D

# Subsurface scattering checks. Prints one line starting with "SSS scene=<name> ...".
#
# User arguments (after "--"):
#   --scene=leak|texture|terminator|leaf|candle|head   (default terminator)
#   --sss=0|1       screen-space scattering strength of the skin/wax/leaf material (default 1)
#   --skin=0|1      skin profile (default 1)
#   --trans=0|1     transmittance (default 0)
#   --depth=<transmittance depth> (leaf, candle, slab), --thick_cm=<slab thickness>, --light=directional|omni (slab)
#   --out=<file.png> --frames=<n>
# Without the ones above the scene is built once, rendered, measured, then (for leak and texture) built again for the comparison.

var cam: Camera3D
var world_env: WorldEnvironment
var args := {}

func arg(name: String, default: Variant) -> Variant:
	return args.get(name, default)

func _render(frames: int = 12) -> Image:
	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()

func _mat(albedo: Color, sss: float, skin: bool, trans: bool, trans_color := Color(1, 0.5, 0.3), trans_depth := 0.3, tex: Texture2D = null) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = albedo
	if tex:
		m.albedo_texture = tex
	m.roughness = 0.6
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	if sss > 0.0:
		m.subsurf_scatter_enabled = true
		m.subsurf_scatter_strength = sss
		m.subsurf_scatter_skin_mode = skin
		if trans:
			m.subsurf_scatter_transmittance_enabled = true
			m.subsurf_scatter_transmittance_color = trans_color
			m.subsurf_scatter_transmittance_depth = trans_depth
			m.subsurf_scatter_transmittance_boost = 0.3
	return m

func _sphere(pos: Vector3, r: float, m: Material, scale := Vector3.ONE) -> MeshInstance3D:
	var mesh := SphereMesh.new()
	mesh.radius = r
	mesh.height = r * 2.0
	mesh.radial_segments = 96
	mesh.rings = 48
	var mi := MeshInstance3D.new()
	mi.mesh = mesh
	mi.material_override = m
	mi.position = pos
	mi.scale = scale
	add_child(mi)
	return mi

func _clear() -> void:
	for c in get_children():
		if c != cam and c != world_env:
			c.queue_free()
	await get_tree().process_frame

func _light(rot_deg: Vector3, energy: float, shadow: bool) -> DirectionalLight3D:
	var l := DirectionalLight3D.new()
	l.rotation_degrees = rot_deg
	l.light_energy = energy
	l.shadow_enabled = shadow
	add_child(l)
	return l

func _lum(c: Color) -> float:
	return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		var kv: PackedStringArray = a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	var scene: String = arg("scene", "terminator")
	var sss := float(arg("sss", 1))
	var skin := int(arg("skin", 1)) == 1
	var trans := int(arg("trans", 0)) == 1
	var out: String = arg("out", "")
	var frames := int(arg("frames", 12))

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.02, 0.02, 0.025)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.5, 0.55, 0.6)
	env.ambient_light_energy = 0.15
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	world_env = WorldEnvironment.new()
	world_env.environment = env
	add_child(world_env)
	cam = Camera3D.new()
	cam.fov = 40.0
	cam.far = 100.0
	add_child(cam)
	cam.current = true

	var line := "SSS scene=%s sss=%s skin=%s trans=%s" % [scene, sss, skin, trans]
	match scene:
		"leak":
			line += await _scene_leak(skin, out, frames)
		"texture":
			line += await _scene_texture(skin, out, frames)
		"terminator":
			line += await _scene_terminator(sss, skin, out, frames)
		"glow":
			line += await _scene_glow(sss, skin, out, frames)
		"slab":
			line += await _scene_slab(out, frames)
		"leaf":
			line += await _scene_leaf(sss, trans, out, frames)
		"candle":
			line += await _scene_candle(sss, trans, out, frames)
		"head":
			line += await _scene_head(sss, skin, trans, out, frames)
	print(line)
	get_tree().quit()

# A red SSS sphere in front of a larger green SSS sphere. Colour of the far sphere's pixels, once with the near sphere in
# the scattering pass and once without. The difference is light that crossed the depth jump.
func _scene_leak(skin: bool, out: String, frames: int) -> String:
	_light(Vector3(-20, -25, 0), 1.2, false)
	var near := _sphere(Vector3(-0.5, 0, -4), 0.8, _mat(Color(0.9, 0.1, 0.1), 1.0, skin, false))
	_sphere(Vector3(1.0, 0, -9), 3.0, _mat(Color(0.1, 0.8, 0.1), 1.0, skin, false))
	var with_near := await _render(frames)
	if out != "":
		with_near.save_png(out)
	near.material_override = _mat(Color(0.9, 0.1, 0.1), 0.0, skin, false)
	var without := await _render(frames)
	var n := 0
	var sum := 0.0
	var mx := 0.0
	for y in range(0, with_near.get_height(), 1):
		for x in range(0, with_near.get_width(), 1):
			var b := without.get_pixel(x, y)
			if b.g > 0.1 and b.g > 2.5 * b.r:
				var a := with_near.get_pixel(x, y)
				var d := a.srgb_to_linear().r - b.srgb_to_linear().r
				n += 1
				sum += d
				mx = maxf(mx, d)
	return " far_pixels=%d mean_red_leak=%.5f max_red_leak=%.4f" % [n, sum / maxf(n, 1), mx]

# A sphere with a fine checker texture. Contrast (standard deviation of luminance in a central patch) with and without scattering.
func _scene_texture(skin: bool, out: String, frames: int) -> String:
	_light(Vector3(-20, -25, 0), 1.3, false)
	var img := Image.create(256, 128, false, Image.FORMAT_RGB8)
	for y in 128:
		for x in 256:
			var c := ((x / 4) + (y / 4)) % 2 == 0
			img.set_pixel(x, y, Color(0.9, 0.7, 0.6) if c else Color(0.45, 0.3, 0.25))
	var tex := ImageTexture.create_from_image(img)
	var s := _sphere(Vector3(0, 0, -3), 1.0, _mat(Color(1, 1, 1), 0.0, skin, false, Color.WHITE, 0.3, tex))
	var base := await _render(frames)
	s.material_override = _mat(Color(1, 1, 1), 1.0, skin, false, Color.WHITE, 0.3, tex)
	var sc := await _render(frames)
	if out != "":
		sc.save_png(out)
	var c := cam.unproject_position(Vector3(0.0, 0, -2.0))
	var r := ""
	for pair in [["off", base], ["on", sc]]:
		var im: Image = pair[1]
		var vals := PackedFloat32Array()
		for y in range(int(c.y) - 30, int(c.y) + 30):
			for x in range(int(c.x) - 30, int(c.x) + 30):
				vals.append(_lum(im.get_pixel(x, y).srgb_to_linear()))
		var mean := 0.0
		for v in vals:
			mean += v
		mean /= vals.size()
		var var_ := 0.0
		for v in vals:
			var_ += (v - mean) * (v - mean)
		r += " %s_mean=%.4f %s_std=%.4f" % [pair[0], mean, pair[0], sqrt(var_ / vals.size())]
	return r

# Sphere lit from the side. Linear RGB along the equator from the lit side over the terminator into the shadow.
func _scene_terminator(sss: float, skin: bool, out: String, frames: int) -> String:
	_light(Vector3(0, -90, 0), 1.5, false) # shines to -x... rotated so light comes from +x
	_sphere(Vector3(0, 0, -4), 1.0, _mat(Color(0.85, 0.55, 0.45), sss, skin, false))
	var im := await _render(frames)
	if out != "":
		im.save_png(out)
	var c := cam.unproject_position(Vector3(0, 0, -4))
	var rad := cam.unproject_position(Vector3(1, 0, -4)).x - c.x
	var r := ""
	for f in [-0.95, -0.7, -0.4, -0.15, 0.0, 0.15, 0.4, 0.7, 0.95]:
		var p := im.get_pixel(int(c.x + f * rad), int(c.y)).srgb_to_linear()
		r += " x%.2f=%.4f/%.4f/%.4f" % [f, p.r, p.g, p.b]
	return r

# Red glow behind the terminator in pixels, once with the light from the side (horizontal blur) and once from above (vertical blur).
# A round kernel would give the same numbers in both.
func _scene_glow(sss: float, skin: bool, out: String, frames: int) -> String:
	var l := _light(Vector3(0, -90, 0), 1.5, false)
	_sphere(Vector3(0, 0, -4), 1.0, _mat(Color(0.85, 0.55, 0.45), sss, skin, false))
	var c := cam.unproject_position(Vector3(0, 0, -4))
	var r := ""
	var side := await _render(frames)
	l.rotation_degrees = Vector3(-90, 0, 0)
	var top := await _render(frames)
	if out != "":
		top.save_png(out)
	var amb := side.get_pixel(int(c.x) + 150, int(c.y)).srgb_to_linear().r
	r += " ambient_r=%.4f horizontal(px:r-ambient)" % amb
	for d in [0, 4, 8, 16, 24, 32, 48]:
		r += " %d:%.4f" % [d, side.get_pixel(int(c.x) + d, int(c.y)).srgb_to_linear().r - amb]
	r += " vertical"
	for d in [0, 4, 8, 16, 24, 32, 48]:
		r += " %d:%.4f" % [d, top.get_pixel(int(c.x), int(c.y) + d).srgb_to_linear().r - amb]
	return r

# A slab of the given thickness in cm lit from behind (shadow on). Light that arrives through it: the picture with transmittance minus
# the one without, center patch. The expected value falls like exp(-(8.25 * thickness / depth)^2) (depth = --depth, default 0.4).
func _scene_slab(out: String, frames: int) -> String:
	if arg("light", "directional") == "omni":
		var o := OmniLight3D.new()
		o.position = Vector3(0, 0, -6)
		o.omni_range = 30.0
		o.light_energy = float(arg("energy", 5.0))
		o.shadow_enabled = true
		add_child(o)
	else:
		_light(Vector3(0, 180, 0), 2.0, true)
	var t := float(arg("thick_cm", 2.0)) * 0.01
	var box := BoxMesh.new()
	box.size = Vector3(2, 2, maxf(t, 0.0005))
	var mi := MeshInstance3D.new()
	mi.mesh = box
	mi.position = Vector3(0, 0, -3)
	add_child(mi)
	var depth := float(arg("depth", 0.4))
	mi.material_override = _mat(Color(0.2, 0.55, 0.1), 1.0, false, true, Color(0.4, 0.9, 0.2), depth)
	var with_t := await _render(frames)
	if out != "":
		with_t.save_png(out)
	mi.material_override = _mat(Color(0.2, 0.55, 0.1), 1.0, false, false)
	var without := await _render(frames)
	var c := cam.unproject_position(Vector3(0, 0, -3 + t * 0.5))
	var a := 0.0
	var b := 0.0
	for y in range(-20, 20):
		for x in range(-20, 20):
			a += with_t.get_pixel(int(c.x) + x, int(c.y) + y).srgb_to_linear().g
			b += without.get_pixel(int(c.x) + x, int(c.y) + y).srgb_to_linear().g
	return " thick_cm=%s depth=%s through_green=%.4f expected_shape=%.4f" % [arg("thick_cm", 2.0), depth, (a - b) / 1600.0, exp(-pow(8.25 * t / depth, 2.0))]

# A thin double sided leaf lit only from behind, with and without transmittance.
func _scene_leaf(sss: float, trans: bool, out: String, frames: int) -> String:
	_light(Vector3(0, 180, 0) + Vector3(-15, 0, 0), 2.0, true)
	var q := QuadMesh.new()
	q.size = Vector2(2, 2)
	var mi := MeshInstance3D.new()
	mi.mesh = q
	mi.material_override = _mat(Color(0.2, 0.55, 0.1), sss, false, trans, Color(0.4, 0.9, 0.2), float(arg("depth", 2.0)))
	mi.position = Vector3(0, 0, -3)
	add_child(mi)
	var im := await _render(frames)
	if out != "":
		im.save_png(out)
	var c := cam.unproject_position(Vector3(0, 0, -3))
	var sum := Color(0, 0, 0)
	for y in range(-20, 20):
		for x in range(-20, 20):
			var p := im.get_pixel(int(c.x) + x, int(c.y) + y).srgb_to_linear()
			sum += p
	sum = sum / 1600.0
	return " leaf_center=%.4f/%.4f/%.4f" % [sum.r, sum.g, sum.b]

# A wax candle with a small light behind its top, camera in front.
func _scene_candle(sss: float, trans: bool, out: String, frames: int) -> String:
	var cyl := CylinderMesh.new()
	cyl.top_radius = 0.3
	cyl.bottom_radius = 0.3
	cyl.height = 1.4
	var mi := MeshInstance3D.new()
	mi.mesh = cyl
	mi.material_override = _mat(Color(0.9, 0.82, 0.65), sss, false, trans, Color(1.0, 0.55, 0.25), float(arg("depth", 4.0)))
	mi.position = Vector3(0, 0, -3)
	add_child(mi)
	var o := OmniLight3D.new()
	o.position = Vector3(0, 0.45, -3.55)
	o.light_color = Color(1.0, 0.7, 0.4)
	o.light_energy = 4.0
	o.omni_range = 6.0
	o.shadow_enabled = true
	add_child(o)
	var im := await _render(frames)
	if out != "":
		im.save_png(out)
	var c := cam.unproject_position(Vector3(0, 0.45, -2.7))
	var sum := Color(0, 0, 0)
	for y in range(-6, 6):
		for x in range(-6, 6):
			sum += im.get_pixel(int(c.x) + x, int(c.y) + y).srgb_to_linear()
	sum = sum / 144.0
	return " candle_top=%.4f/%.4f/%.4f" % [sum.r, sum.g, sum.b]

# Head like shape for pictures: skull, nose, two thin ears. Key light from the side and behind.
func _scene_head(sss: float, skin: bool, trans: bool, out: String, frames: int) -> String:
	var m := _mat(Color(0.8, 0.52, 0.42), sss, skin, trans, Color(0.9, 0.25, 0.15), 0.8)
	var head := Node3D.new()
	head.position = Vector3(0, 0, -2.6)
	add_child(head)
	var parts := [
		[Vector3(0, 0, 0), 0.5, Vector3(0.82, 1.0, 0.92)],
		[Vector3(0, -0.06, 0.45), 0.09, Vector3(0.9, 1.3, 1.0)],
		[Vector3(0.43, 0.0, -0.05), 0.15, Vector3(0.22, 1.0, 0.65)],
		[Vector3(-0.43, 0.0, -0.05), 0.15, Vector3(0.22, 1.0, 0.65)],
	]
	for p in parts:
		var mesh := SphereMesh.new()
		mesh.radius = p[1]
		mesh.height = p[1] * 2.0
		mesh.radial_segments = 96
		mesh.rings = 48
		var mi := MeshInstance3D.new()
		mi.mesh = mesh
		mi.material_override = m
		mi.position = p[0]
		mi.scale = p[2]
		head.add_child(mi)
	_light(Vector3(-25, 150, 0), 2.2, true)
	_light(Vector3(-10, -60, 0), 0.5, false)
	cam.position = Vector3(0, 0, 0)
	var im := await _render(frames)
	if out != "":
		im.save_png(out)
	var c := cam.unproject_position(Vector3(0.43, 0.0, -2.65))
	var sum := Color(0, 0, 0)
	for y in range(-4, 4):
		for x in range(-4, 4):
			sum += im.get_pixel(int(c.x) + x, int(c.y) + y).srgb_to_linear()
	sum = sum / 64.0
	return " ear_center=%.4f/%.4f/%.4f" % [sum.r, sum.g, sum.b]
