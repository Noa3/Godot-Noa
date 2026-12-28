extends Node3D

# SkinMaterial v2 layers on a sphere. Prints one line per layer: "SKIN layer=<name> mean=r/g/b peak=<max luma> hf=<high pass std> ...".
#
# User arguments (after "--"):
#   --layer=base|pores|micro|regions|oil|veins|caps|sssmask|all   (default: all layers, one line each)
#   --uv_scale=<f>   SkinMaterial.uv_scale (default 1; the pore tiles must not depend on it)
#   --out=<file.png> (single layer only) --frames=<n>

var args := {}

func arg(name: String, default: Variant) -> Variant:
	return args.get(name, default)

func _normal_tile(freq: float, seed_: int, amp: float) -> ImageTexture:
	# Seamless tile: a sum of sine waves with integer frequencies (random directions and phases), scaled by freq.
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_
	var waves := []
	for i in 14:
		waves.append([rng.randi_range(-6, 6) * ceili(freq), rng.randi_range(-6, 6) * ceili(freq), rng.randf() * TAU, rng.randf_range(0.3, 1.0)])
	var size := 128
	var h := PackedFloat32Array()
	h.resize(size * size)
	for y in size:
		for x in size:
			var v := 0.0
			for w in waves:
				v += w[3] * sin(TAU * (w[0] * float(x) + w[1] * float(y)) / size + w[2])
			h[y * size + x] = v * 0.05
	var img := Image.create(size, size, true, Image.FORMAT_RGB8)
	for y in size:
		for x in size:
			var dx := (h[y * size + (x + 1) % size] - h[y * size + (x + size - 1) % size]) * amp
			var dy := (h[((y + 1) % size) * size + x] - h[((y + size - 1) % size) * size + x]) * amp
			var v := Vector3(-dx, -dy, 1.0).normalized()
			img.set_pixel(x, y, Color(v.x * 0.5 + 0.5, v.y * 0.5 + 0.5, v.z * 0.5 + 0.5))
	img.generate_mipmaps()
	return ImageTexture.create_from_image(img)

func _mask(fn: Callable) -> ImageTexture:
	var size := 128
	var img := Image.create(size, size, true, Image.FORMAT_RGB8)
	for y in size:
		for x in size:
			img.set_pixel(x, y, fn.call(float(x) / size, float(y) / size))
	img.generate_mipmaps()
	return ImageTexture.create_from_image(img)

func _material(layer: String) -> ShaderMaterial:
	var m: ShaderMaterial = ClassDB.instantiate("SkinMaterial")
	m.set_shader_parameter("uv_scale", Vector2(float(arg("uv_scale", 1)), float(arg("uv_scale", 1))))
	m.set_shader_parameter("sss_strength", 0.0)
	m.set_shader_parameter("fuzz", 0.0)
	m.set_shader_parameter("roughness", 0.6)
	m.set_shader_parameter("specular", 0.4)
	var tile := _normal_tile(1.5, 7, 40.0)
	var tile_nose := _normal_tile(3.0, 11, 40.0)
	var tile_fore := _normal_tile(0.8, 13, 40.0)
	if layer in ["pores", "micro", "regions", "oil", "all"]:
		m.set_shader_parameter("detail_normal_texture", tile)
		m.set_shader_parameter("detail_strength", 1.0)
		m.set_shader_parameter("detail_scale", 8.0)
	if layer in ["micro", "all"]:
		m.set_shader_parameter("micro_strength", 1.0)
	if layer in ["regions", "all"]:
		m.set_shader_parameter("detail_normal_nose", tile_nose)
		m.set_shader_parameter("detail_normal_forehead", tile_fore)
		# R nose weight on the left half, G forehead weight on the right half of the UV space, B elsewhere.
		m.set_shader_parameter("detail_region", _mask(func(u, _v): return Color(1, 0, 0) if u < 0.5 else Color(0, 1, 0)))
		m.set_shader_parameter("use_detail_regions", true)
	if layer in ["oil", "all"]:
		m.set_shader_parameter("roughness_texture", _mask(func(_u, _v): return Color(0.2, 0.2, 0.2)))
		m.set_shader_parameter("roughness_texture_weight", 1.0)
		m.set_shader_parameter("oil_strength", 1.0)
	if layer in ["veins", "caps", "all"]:
		# The visible front of the sphere is at the UV seam (u = 0 or 1), so the vein stripe is centered there; capillaries fill the lower half.
		m.set_shader_parameter("vein_texture", _mask(func(u, v): var w := absf(fposmod(u + 0.5, 1.0) - 0.5); return Color(smoothstep(0.12, 0.04, w), 1.0 if v > 0.5 else 0.0, 0)))
		m.set_shader_parameter("vein_strength", 1.0 if layer != "caps" else 0.0)
		if args.has("vcol"):
			m.set_shader_parameter("vein_color", Color(0, 0, 0))
		m.set_shader_parameter("capillary_strength", float(arg("cap", 1)))
	return m

func _setup() -> Camera3D:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.02, 0.02, 0.025)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.5, 0.55, 0.6)
	env.ambient_light_energy = 0.1
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var cam := Camera3D.new()
	cam.fov = 30.0
	add_child(cam)
	cam.current = true
	var l := DirectionalLight3D.new()
	l.rotation_degrees = Vector3(-30, -30, 0)
	l.light_energy = 1.5
	add_child(l)
	return cam

func _lum(c: Color) -> float:
	return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b

func _measure(im: Image, cam: Camera3D, half: bool) -> String:
	var c := cam.unproject_position(Vector3(0, 0, -3))
	var rad := (cam.unproject_position(Vector3(1, 0, -3)).x - c.x) * 0.8
	var sum := Color(0, 0, 0)
	var n := 0
	var peak := 0.0
	var lums := []
	for y in range(-int(rad), int(rad) + 1):
		for x in range(-int(rad), int(rad) + 1):
			if x * x + y * y > rad * rad:
				continue
			var p := im.get_pixel(int(c.x) + x, int(c.y) + y).srgb_to_linear()
			sum += p
			n += 1
			peak = maxf(peak, _lum(p))
			lums.append(_lum(p))
	sum = sum / float(n)
	# High-pass: difference to the 5x5 box mean, root mean square (relief contrast).
	var hf := 0.0
	var hn := 0
	for y in range(-int(rad) + 3, int(rad) - 2):
		for x in range(-int(rad) + 3, int(rad) - 2):
			if x * x + y * y > (rad - 3) * (rad - 3):
				continue
			var b := 0.0
			for dy in range(-2, 3):
				for dx in range(-2, 3):
					b += _lum(im.get_pixel(int(c.x) + x + dx, int(c.y) + y + dy).srgb_to_linear())
			b /= 25.0
			var d := _lum(im.get_pixel(int(c.x) + x, int(c.y) + y).srgb_to_linear()) - b
			hf += d * d
			hn += 1
	return "mean=%.4f/%.4f/%.4f peak=%.4f hf=%.5f" % [sum.r, sum.g, sum.b, peak, sqrt(hf / maxf(hn, 1))]

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		var kv: PackedStringArray = a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	var frames := int(arg("frames", 6))
	var cam := _setup()
	var layers: Array = ["base", "pores", "micro", "regions", "oil", "veins", "caps", "all"]
	if args.has("layer"):
		layers = [str(args["layer"])]
	var mi := MeshInstance3D.new()
	var sm := SphereMesh.new()
	sm.radial_segments = 128
	sm.rings = 64
	mi.mesh = sm
	mi.position = Vector3(0, 0, -3)
	add_child(mi)
	for layer in layers:
		mi.material_override = _material(layer)
		for i in frames:
			await get_tree().process_frame
		await RenderingServer.frame_post_draw
		var im := get_viewport().get_texture().get_image()
		if args.has("out") and layers.size() == 1:
			im.save_png(str(args["out"]))
		print("SKIN layer=%s uv_scale=%s %s" % [layer, arg("uv_scale", 1), _measure(im, cam, false)])
	get_tree().quit()
