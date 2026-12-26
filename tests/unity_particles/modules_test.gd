extends Node3D
# Renders the Unity-style modules of ParticleProcessMaterial side by side and saves a montage.
# Run in the project folder: godot --rendering-driver vulkan --main-scene res://modules_test.tscn -- --out=/tmp/modules.png
# Needs a window system and a Vulkan or OpenGL driver (lavapipe / llvmpipe is enough).

var out_path := "/tmp/unity_particles_modules.png"

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out_path = a.substr(6)
	get_window().size = Vector2i(1280, 640)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.08, 0.08, 0.1)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 20.0
	cam.position = Vector3(0, 0, 10)
	add_child(cam)
	var names := ["Force X", "No force", "Speed modifier", "Color by speed", "Noise", "Noise off", "Rotation by speed", "Row 1", "Random row", "Stretch", "Stretch off", "Whole sheet"]
	for i in names.size():
		var col := i % 6
		var row := i / 6
		var p := _make_system(names[i])
		p.position = Vector3(-12.5 + col * 5.0, -1.0 - row * 8.0, 0)
		add_child(p)
	await get_tree().create_timer(3.0).timeout
	await RenderingServer.frame_post_draw
	get_viewport().get_texture().get_image().save_png(out_path)
	print("saved ", out_path)
	get_tree().quit()

func _sheet_texture() -> ImageTexture:
	var img := Image.create(64, 48, false, Image.FORMAT_RGBA8)
	for y in 48:
		for x in 64:
			var c := Color(0.2, 0.2, 0.2)
			var row := y / 16
			var colm := x / 16
			var k := 0.45 + 0.18 * colm
			if row == 0: c = Color(k, 0.1, 0.1)
			if row == 1: c = Color(0.1, k, 0.1)
			if row == 2: c = Color(0.15, 0.3, k + 0.2)
			if x % 16 == 0 or y % 16 == 0: c = Color(0, 0, 0)
			img.set_pixel(x, y, c)
	return ImageTexture.create_from_image(img)

func _curve(points: Array) -> Curve:
	# A Curve clamps to its value range (default 0 to 1), so widen it to the points.
	var c := Curve.new()
	var lo := 0.0
	var hi := 1.0
	for p in points:
		lo = minf(lo, p[1])
		hi = maxf(hi, p[1])
	c.min_value = lo
	c.max_value = hi
	for p in points:
		c.add_point(Vector2(p[0], p[1]))
	return c

func _make_system(label_text: String) -> GPUParticles3D:
	var m := ParticleProcessMaterial.new()
	m.direction = Vector3(0, 1, 0)
	m.spread = 12.0
	m.initial_velocity_min = 3.0
	m.initial_velocity_max = 3.0
	m.gravity = Vector3.ZERO
	m.scale_min = 0.5
	m.scale_max = 0.5
	var mesh := QuadMesh.new()
	mesh.size = Vector2(0.3, 0.3)
	var mat := StandardMaterial3D.new()
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.albedo_color = Color(1.0, 0.85, 0.3)
	mat.vertex_color_use_as_albedo = true
	mat.billboard_mode = BaseMaterial3D.BILLBOARD_PARTICLES
	mat.billboard_keep_scale = true
	mesh.material = mat
	match label_text:
		"Force X":
			var t := CurveXYZTexture.new()
			t.curve_x = _curve([[0, 0.0], [1, 4.0]])
			t.curve_y = _curve([[0, 0.0], [1, 0.0]])
			t.curve_z = _curve([[0, 0.0], [1, 0.0]])
			m.force_curve = t
		"Speed modifier":
			var t := CurveTexture.new()
			t.curve = _curve([[0, 1.0], [0.7, 0.0], [1, 0.0]])
			m.speed_modifier_curve = t
		"Color by speed":
			m.gravity = Vector3(0, -5.0, 0)
			m.initial_velocity_min = 4.0
			m.initial_velocity_max = 6.0
			var g := Gradient.new()
			g.set_color(0, Color(0.2, 0.4, 1.0))
			g.set_color(1, Color(1.0, 0.2, 0.1))
			var gt := GradientTexture1D.new()
			gt.gradient = g
			m.color_by_speed_ramp = gt
			m.color_by_speed_range = Vector2(0.0, 6.0)
		"Noise":
			m.noise_enabled = true
			m.noise_strength = 3.0
			m.noise_frequency = 0.8
			m.noise_scroll_speed = 0.5
			m.noise_octaves = 2
		"Rotation by speed":
			mesh.size = Vector2(0.6, 0.12)
			var t := CurveTexture.new()
			t.curve = _curve([[0, 0.0], [1, 720.0]])
			m.rotation_by_speed_curve = t
			m.rotation_by_speed_range = Vector2(0.0, 3.0)
			m.angle_min = 0.0
			m.angle_max = 0.0
			var t2 := CurveTexture.new()
			t2.curve = _curve([[0, 1.0], [1, 0.2]])
			m.speed_modifier_curve = t2
		"Row 1", "Random row", "Whole sheet":
			mat.albedo_texture = _sheet_texture()
			mat.particles_anim_h_frames = 4
			mat.particles_anim_v_frames = 3
			mat.particles_anim_loop = false
			mesh.size = Vector2(0.5, 0.5)
			m.anim_speed_min = 1.0
			m.anim_speed_max = 1.0
			if label_text == "Row 1":
				m.anim_row_mode = ParticleProcessMaterial.ANIM_ROW_SINGLE
				m.anim_rows = 3
				m.anim_row = 1
			elif label_text == "Random row":
				m.anim_row_mode = ParticleProcessMaterial.ANIM_ROW_RANDOM
				m.anim_rows = 3
		"Stretch", "Stretch off":
			# Stretched billboard: the particle transform faces the camera and points along the velocity.
			mat.billboard_mode = BaseMaterial3D.BILLBOARD_DISABLED
			mesh.size = Vector2(0.15, 1.0)
			m.direction = Vector3(1, 1, 0)
			m.spread = 25.0
			m.initial_velocity_min = 2.0
			m.initial_velocity_max = 5.0
			m.gravity = Vector3(0, -4.0, 0)
			if label_text == "Stretch":
				m.particle_flag_stretch_to_velocity = true
				m.stretch_length_scale = 0.5
				m.stretch_speed_scale = 0.35
	var g := GPUParticles3D.new()
	if label_text == "Stretch":
		g.transform_align = GPUParticles3D.TRANSFORM_ALIGN_Z_BILLBOARD_Y_TO_VELOCITY
	g.process_material = m
	g.draw_pass_1 = mesh
	g.amount = 250
	g.lifetime = 1.2
	g.preprocess = 2.0
	g.randomness = 0.0
	g.fixed_fps = 0
	g.visibility_aabb = AABB(Vector3(-10, -10, -10), Vector3(20, 20, 20))
	var l := Label3D.new()
	l.text = label_text
	l.pixel_size = 0.01
	l.font_size = 40
	l.position = Vector3(0, -0.6, 0)
	g.add_child(l)
	return g
