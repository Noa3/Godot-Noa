extends Node3D

# Colour handling of the material types in the three renderers. Prints "MATSRGB <case> r g b" (mean linear colour of the middle of the
# object); the values of a case must agree in Forward+, Mobile and Compatibility (run_all.sh compares them). Compatibility works in
# sRGB, so factors, linear literals and BACKLIGHT of a shader need the encoding described in docs/godot-noa/SHADERS_ALL_RENDERERS.md.
# User arguments (after "--"): --frames=N   --only=<case>

func _frames(n: int) -> void:
	for i in n:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw

func _eye_mesh() -> ArrayMesh:
	# A sphere whose UV is planar at the front (+Z), so the iris is a disc around (0.5, 0.5).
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
	# Opaque, mid gray with a little pattern: only the brightness variation of the legacy hair matters here.
	var img := Image.create(64, 64, false, Image.FORMAT_RGBA8)
	for x in 64:
		for y in 64:
			var g := 0.35 + 0.3 * float((x / 4 + y / 4) % 2)
			img.set_pixel(x, y, Color(g, g, g, 1.0))
	return ImageTexture.create_from_image(img)

func _mean(img: Image, radius: int) -> Vector3:
	var c := Vector3()
	var n := 0
	var cx := img.get_width() / 2
	var cy := img.get_height() / 2
	for dy in range(-radius, radius + 1, 2):
		for dx in range(-radius, radius + 1, 2):
			var p := img.get_pixel(cx + dx, cy + dy).srgb_to_linear()
			c += Vector3(p.r, p.g, p.b)
			n += 1
	return c / n

func _ready() -> void:
	var frames := 15
	var only := ""
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a.begins_with("--only="):
			only = a.substr(7)
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	env.sky = Sky.new()
	env.sky.sky_material = ProceduralSkyMaterial.new()
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.ambient_light_energy = 0.4
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 4)
	cam.fov = 22
	add_child(cam)
	var light := DirectionalLight3D.new()
	add_child(light)
	var mi := MeshInstance3D.new()
	add_child(mi)

	var sphere := SphereMesh.new()
	sphere.radial_segments = 96
	sphere.rings = 48
	var quad := QuadMesh.new()
	quad.size = Vector2(1.6, 1.6)
	var eye_mesh := _eye_mesh()

	# name -> [mesh, class, parameters, light rotation (degrees), mean radius in pixels]
	var cases := {
		"iridescent": [sphere, "IridescentMaterial", {}, Vector3(-25, -30, 0), 60],
		"eye_iris_limbal": [eye_mesh, "EyeMaterial", {"iris_radius": 0.42, "limbal_ring": 0.9, "pupil_size": 0.0, "iris_color_inner": Color(0.5, 0.35, 0.2), "iris_color_outer": Color(0.3, 0.4, 0.3)}, Vector3(-15, -20, 0), 70],
		"eye_veins": [eye_mesh, "EyeMaterial", {"iris_radius": 0.05, "redness": 1.0}, Vector3(-15, -20, 0), 70],
		"hair_backlight": [quad, "HairMaterial", {"translucency": 1.0, "color_variation": 0.0, "root_color": Color(0.5, 0.3, 0.15), "tip_color": Color(0.5, 0.3, 0.15)}, Vector3(0, 180, 0), 40],
		"hair_variation": [quad, "HairMaterial", {"color_variation": 1.0, "translucency": 0.0, "root_color": Color(0.5, 0.3, 0.15), "tip_color": Color(0.5, 0.3, 0.15)}, Vector3(-25, -30, 0), 40],
	}
	for k in cases:
		if only != "" and only != k:
			continue
		var c: Array = cases[k]
		mi.mesh = c[0]
		var m = ClassDB.instantiate(c[1])
		if c[1] == "HairMaterial":
			m.set_shader_parameter("strand_texture", _strand_texture())
		for p in c[2]:
			m.set_shader_parameter(p, c[2][p])
		mi.material_override = m
		light.rotation_degrees = c[3]
		await _frames(frames)
		var v := _mean(get_viewport().get_texture().get_image(), c[4])
		print("MATSRGB %s %.4f %.4f %.4f" % [k, v.x, v.y, v.z])
	get_tree().quit()
