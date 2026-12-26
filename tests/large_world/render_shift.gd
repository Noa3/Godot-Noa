extends SceneTree
# Renders a scene at 1.5 km from the zero point, moves the whole world by one cell with a FloatingOrigin and
# compares the picture before the shift (A), in the frame right after it (B) and one frame later (C).
# A rigid shift of everything must not change the picture. Prints how many pixels differ.
# Run (window needed, e.g. xvfb-run): godot --path tests/large_world --resolution 640x400 -s render_shift.gd -- --case=particles|trails|cpu|fog|taa [--noshift]

const BASE := 1500.0

func _initialize() -> void:
	var case_name := "particles"
	var no_shift := "--noshift" in OS.get_cmdline_user_args()
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--case="):
			case_name = a.substr(7)
	RenderingServer.set_default_clear_color(Color(0.05, 0.05, 0.08))
	await _run(case_name, no_shift)
	quit()

func _unshaded(c: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.albedo_color = c
	return m

func _grab() -> Image:
	await RenderingServer.frame_post_draw
	await RenderingServer.frame_post_draw
	return root.get_texture().get_image()

func _diff(a: Image, b: Image) -> String:
	var da := a.get_data()
	var db := b.get_data()
	var n := 0
	var total := 0.0
	var px := a.get_width() * a.get_height()
	var fmt_bytes := da.size() / px
	for i in range(0, da.size(), fmt_bytes):
		var d := 0
		for k in 3:
			d = maxi(d, absi(da[i + k] - db[i + k]))
			total += absi(da[i + k] - db[i + k])
		if d > 8:
			n += 1
	return "%d px differ (of %d), mean abs diff %.4f" % [n, px, total / (px * 3.0)]

func _run(case_name: String, no_shift: bool) -> void:
	var world := Node3D.new()
	world.name = "World"
	root.add_child(world)
	var origin := FloatingOrigin.new()
	origin.name = "Origin"
	origin.enabled = false
	world.add_child(origin)
	var cam := Camera3D.new()
	cam.name = "Camera3D"
	cam.position = Vector3(BASE, 0, 4)
	cam.current = true
	world.add_child(cam)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.05, 0.05, 0.08)
	var we := WorldEnvironment.new()
	we.environment = env
	world.add_child(we)

	var wall := MeshInstance3D.new()
	var q := QuadMesh.new()
	q.size = Vector2(12, 8)
	wall.mesh = q
	var wm := StandardMaterial3D.new()
	wm.albedo_color = Color(0.4, 0.4, 0.45)
	wall.material_override = wm
	wall.position = Vector3(BASE, 0, -3)
	world.add_child(wall)
	var box := MeshInstance3D.new()
	box.mesh = BoxMesh.new()
	box.position = Vector3(BASE + 1.5, -1, -1)
	box.rotation_degrees = Vector3(20, 30, 0)
	world.add_child(box)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	sun.shadow_enabled = true
	world.add_child(sun)

	match case_name:
		"particles", "trails":
			var p := GPUParticles3D.new()
			p.name = "Particles"
			var pm := ParticleProcessMaterial.new()
			pm.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_SPHERE
			pm.emission_sphere_radius = 1.2
			pm.gravity = Vector3.ZERO
			pm.initial_velocity_min = 0.0
			pm.initial_velocity_max = 0.6 if case_name == "trails" else 0.0
			pm.scale_min = 0.5
			p.process_material = pm
			var sm := SphereMesh.new()
			sm.radius = 0.06
			sm.height = 0.12
			sm.radial_segments = 8
			sm.rings = 4
			sm.material = _unshaded(Color(1, 0.7, 0.2))
			p.draw_pass_1 = sm
			p.amount = 120
			p.lifetime = 100.0
			p.explosiveness = 1.0
			p.one_shot = true
			p.local_coords = false
			p.fixed_fps = 60
			p.visibility_aabb = AABB(Vector3(-20, -20, -20), Vector3(40, 40, 40))
			if case_name == "trails":
				p.trail_enabled = true
				p.trail_lifetime = 0.5
				var tm := RibbonTrailMesh.new()
				tm.size = 0.05
				tm.sections = 4
				tm.section_length = 0.1
				tm.section_segments = 2
				tm.material = _unshaded(Color(0.4, 0.8, 1.0))
				p.draw_pass_1 = tm
			p.position = Vector3(BASE, 0, 0)
			world.add_child(p)
			p.emitting = true
			await create_timer(1.5).timeout
			if not "--live" in OS.get_cmdline_user_args():
				p.speed_scale = 0.0 # freeze, so only the shift can change the picture
		"cpu":
			var p := CPUParticles3D.new()
			p.name = "Particles"
			p.emission_shape = CPUParticles3D.EMISSION_SHAPE_SPHERE
			p.emission_sphere_radius = 1.2
			p.gravity = Vector3.ZERO
			p.initial_velocity_min = 0.0
			p.initial_velocity_max = 0.0
			var sm := SphereMesh.new()
			sm.radius = 0.06
			sm.height = 0.12
			sm.radial_segments = 8
			sm.rings = 4
			sm.material = _unshaded(Color(1, 0.7, 0.2))
			p.mesh = sm
			p.amount = 120
			p.lifetime = 100.0
			p.explosiveness = 1.0
			p.one_shot = true
			p.local_coords = false
			p.position = Vector3(BASE, 0, 0)
			world.add_child(p)
			p.emitting = true
			await create_timer(1.0).timeout
			p.speed_scale = 0.0
		"fog":
			env.volumetric_fog_enabled = true
			env.volumetric_fog_density = 0.06
			env.volumetric_fog_gi_inject = 0.0
			var om := OmniLight3D.new()
			om.position = Vector3(BASE, 1.5, -1.0)
			om.omni_range = 8.0
			om.light_energy = 4.0
			om.light_volumetric_fog_energy = 4.0
			world.add_child(om)
		"taa":
			root.use_taa = true

	await create_timer(0.5).timeout
	var a := await _grab()
	var a2 := await _grab()
	print("case=%s  steady (A vs next frame): %s" % [case_name, _diff(a, a2)])
	if not no_shift:
		origin.shift_by_cells(Vector3i(1, 0, 0))
	var b := await _grab_one()
	var c := await _grab_one()
	var d := await _grab()
	for i in 40:
		await RenderingServer.frame_post_draw
	var e := await _grab()
	print("case=%s  A vs E (42 frames later):       %s" % [case_name, _diff(a2, e)])
	print("case=%s  A vs B (frame after the shift): %s" % [case_name, _diff(a2, b)])
	print("case=%s  A vs C (two frames after):      %s" % [case_name, _diff(a2, c)])
	print("case=%s  A vs D (settled):               %s" % [case_name, _diff(a2, d)])
	if "--save" in OS.get_cmdline_user_args():
		a2.save_png("/tmp/shift_%s_A.png" % case_name)
		b.save_png("/tmp/shift_%s_B.png" % case_name)
		d.save_png("/tmp/shift_%s_D.png" % case_name)
	world.queue_free()
	await process_frame

func _grab_one() -> Image:
	await RenderingServer.frame_post_draw
	return root.get_texture().get_image()
