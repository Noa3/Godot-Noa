extends Node3D

# The smallest area light test: one light, one white wall, nothing else, no bounce light.
# It tells which renderer shows the right brightness: the pixel on a white diffuse wall below the light must be
# albedo * L * F, with L = light energy (as radiance of the light surface) and F = the form factor of the light seen from the wall point.
#   --kind=area|omni   --e=<energy>   --size=<m>   --d=<m>   --pt=<bounces> (default -1: raster only)   --out=<png>
# Prints MINI_CENTER (mean of the centre 16 x 16 pixels, converted to linear) and MINI_ANALYTIC (albedo * e * F, area only).

func _ready() -> void:
	var kind := "area"
	var e := 1.0
	var size := 1.0
	var d := 2.0
	var pt := -1
	var out := "/tmp/mini.png"
	var frames := 60
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--kind="):
			kind = a.substr(7)
		elif a.begins_with("--e="):
			e = float(a.substr(4))
		elif a.begins_with("--size="):
			size = float(a.substr(7))
		elif a.begins_with("--d="):
			d = float(a.substr(4))
		elif a.begins_with("--pt="):
			pt = int(a.substr(5))
		elif a.begins_with("--out="):
			out = a.substr(6)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color.BLACK
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	if pt >= 0:
		env.pathtracing_enabled = true
		env.pathtracing_max_bounces = pt
		env.pathtracing_samples_per_pixel = 16
		env.set("pathtracing_denoiser", 2)
		RenderingServer.set_raytracing_mode(RenderingServer.RAYTRACING_MODE_PATHTRACED)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	# The wall: a white diffuse plate facing +z at z = -d.
	var mi := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = Vector3(20, 20, 0.2)
	mi.mesh = bm
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(1, 1, 1)
	mat.roughness = 1.0
	mat.metallic_specular = 0.0
	mi.material_override = mat
	mi.position = Vector3(0, 0, -d - 0.1)
	add_child(mi)
	if kind == "area":
		var al := AreaLight3D.new()
		al.area_size = Vector2(size, size)
		al.area_range = 50.0
		al.light_energy = e
		add_child(al) # at the origin, looking along -z
	else:
		var ol := OmniLight3D.new()
		ol.omni_range = 50.0
		ol.light_energy = e
		add_child(ol)
	var c := Camera3D.new()
	add_child(c)
	c.look_at_from_position(Vector3(d * 0.9, 0, 0), Vector3(0, 0, -d))
	c.fov = 60
	c.current = true
	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	img.save_png(out)
	var cx := img.get_width() / 2
	var cy := img.get_height() / 2
	var sum := 0.0
	for y in range(cy - 8, cy + 8):
		for x in range(cx - 8, cx + 8):
			var col: Color = img.get_pixel(x, y).srgb_to_linear() # the saved picture is sRGB encoded
			sum += col.r * 0.2126 + col.g * 0.7152 + col.b * 0.0722
	sum /= 256.0
	var a := size * 0.5 / d
	var s := a / sqrt(1.0 + a * a)
	var f := 4.0 / PI * s * atan(s)
	print("MINI_CENTER ", snappedf(sum, 0.00001), " kind=", kind, " e=", e, " size=", size, " d=", d, " pt=", pt)
	print("MINI_ANALYTIC ", snappedf(e * f, 0.00001), " (form factor ", snappedf(f, 0.00001), "; omni of the same energy gives ", snappedf(e / (d * d), 0.00001), ")")
	get_tree().quit()
