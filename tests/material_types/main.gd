extends Node3D

# Shows one object per material type (sheen, iridescent, skin, hair, eye) and saves a screenshot.
# User arguments (after "--"):
#   --out=<file.png>   where to save the screenshot
#   --frames=<n>       frames to wait before the screenshot (default 30)
#   --plain            use a StandardMaterial3D on every object instead (for comparison)
#   --only=<name>      show only sheen, iridescent, skin, hair or eye (larger)
#   --rot=<degrees>    turn the object around Y (to see parallax and angle dependent colours)
#   --param=<name>=<float>  set a float shader parameter on the shown material (with --only)
#   --save             save and load the materials as .tres and print SAVE checks (no screenshot)

func _make_eye_mesh() -> ArrayMesh:
	# A sphere whose UV is planar at the front, so the iris is a disc around (0.5, 0.5).
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	var rings := 48
	var segs := 64
	var verts: Array[Vector3] = []
	for r in rings + 1:
		var phi := PI * float(r) / float(rings)
		for s in segs + 1:
			var th := TAU * float(s) / float(segs)
			verts.append(Vector3(sin(phi) * cos(th), cos(phi), sin(phi) * sin(th)))
	# Front is +Z (theta = 90 degrees).
	for r in rings:
		for s in segs:
			var i0 := r * (segs + 1) + s
			var i1 := i0 + 1
			var i2 := i0 + segs + 1
			var i3 := i2 + 1
			for idx in [i0, i2, i1, i1, i2, i3]:
				var v: Vector3 = verts[idx]
				st.set_normal(v)
				st.set_uv(Vector2(0.5 + v.x * 0.5, 0.5 - v.y * 0.5))
				st.add_vertex(v)
	return st.commit()

func _strand_texture() -> ImageTexture:
	var img := Image.create(128, 256, false, Image.FORMAT_RGBA8)
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for x in 128:
		var strand := rng.randf()
		var width := 0.55 + 0.4 * rng.randf()
		var edge := absf(fmod(float(x), 4.0) - 2.0) / 2.0
		for y in 256:
			var taper := 1.0 - float(y) / 256.0 * 0.5
			var a := 1.0 if edge < width * taper else 0.0
			img.set_pixel(x, y, Color(strand, strand, strand, a))
	img.generate_mipmaps()
	return ImageTexture.create_from_image(img)

func _ready() -> void:
	var out := "user://shot.png"
	var frames := 30
	var plain := false
	var only := ""
	var save := false
	var rot := 0.0
	var params := {}
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a == "--plain":
			plain = true
		elif a.begins_with("--only="):
			only = a.substr(7)
		elif a.begins_with("--rot="):
			rot = float(a.substr(6))
		elif a.begins_with("--param="):
			var kv := a.substr(8).split("=")
			params[kv[0]] = float(kv[1])
		elif a == "--save":
			save = true

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.1, 0.11, 0.13)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.35, 0.37, 0.4)
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var key := DirectionalLight3D.new()
	key.rotation_degrees = Vector3(-35, -40, 0)
	key.light_energy = 2.0
	add_child(key)
	var back := DirectionalLight3D.new()
	back.rotation_degrees = Vector3(-20, 150, 0)
	back.light_energy = 1.5
	add_child(back)

	var names := ["sheen", "iridescent", "skin", "hair", "eye"]
	var materials := {
		"sheen": SheenMaterial.new(),
		"iridescent": IridescentMaterial.new(),
		"skin": SkinMaterial.new(),
		"hair": HairMaterial.new(),
		"eye": EyeMaterial.new(),
	}

	if save:
		_check_save(materials)
		get_tree().quit()
		return

	materials["hair"].set_shader_parameter("strand_texture", _strand_texture())

	if only != "":
		for k in params:
			materials[only].set_shader_parameter(k, params[k])
	var shown := names if only == "" else [only]
	var count := shown.size()
	var scale := 1.0 if count > 1 else 2.2
	for i in count:
		var n: String = shown[i]
		var mi := MeshInstance3D.new()
		if n == "hair":
			var quad := QuadMesh.new()
			quad.size = Vector2(1.2, 1.8)
			mi.mesh = quad
			mi.rotation_degrees = Vector3(0, 25, 0)
		elif n == "eye":
			mi.mesh = _make_eye_mesh()
		else:
			var sphere := SphereMesh.new()
			sphere.radial_segments = 96
			sphere.rings = 48
			mi.mesh = sphere
		if plain:
			var std := StandardMaterial3D.new()
			std.albedo_color = Color(0.7, 0.4, 0.4)
			mi.material_override = std
		else:
			mi.material_override = materials[n]
		mi.position = Vector3((float(i) - float(count - 1) * 0.5) * 2.4, 0, 0)
		mi.scale = Vector3.ONE * scale
		mi.rotation_degrees.y += rot
		if n == "eye":
			mi.scale = Vector3.ONE * scale * 0.95
		add_child(mi)

	var cam := Camera3D.new()
	cam.position = Vector3(0, 0.2, 9.5 if count > 1 else 6.0)
	add_child(cam)
	cam.current = true

	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	get_viewport().get_texture().get_image().save_png(out)
	print("SAVED ", out)
	get_tree().quit()

func _check_save(materials: Dictionary) -> void:
	var sk: SkinMaterial = materials["skin"]
	sk.set_shader_parameter("sss_strength", 0.33)
	var err := ResourceSaver.save(sk, "user://skin_test.tres")
	var text := FileAccess.get_file_as_string("user://skin_test.tres")
	print("SAVE err=", err, " has_shader_code=", text.contains("shader_type"), " has_param=", text.contains("sss_strength"), " bytes=", text.length())
	var loaded := load("user://skin_test.tres") as SkinMaterial
	print("SAVE loaded_class=", loaded.get_class(), " sss=", loaded.get_shader_parameter("sss_strength"), " shader_valid=", loaded.shader != null)
	var a := SkinMaterial.new()
	var b := SkinMaterial.new()
	print("SAVE shared_shader=", a.shader == b.shader)
	var rid_ok := loaded.get_rid().is_valid()
	print("SAVE rid_ok=", rid_ok)
