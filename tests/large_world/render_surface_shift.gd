extends SceneTree
# Checks that a SurfaceLayerMaterial (noise and world space texture by world position) does not change when a
# FloatingOrigin shifts the world, if world_origin_parameter is set; and that it does change without it.
# Run (window needed, e.g. xvfb-run): godot --path tests/large_world --resolution 640x400 -s render_surface_shift.gd
# Exit code 0 = all good.

const BASE := 1500.0

var failures := 0

func check(ok: bool, text: String) -> void:
	print(("ok   " if ok else "FAIL ") + text)
	if not ok:
		failures += 1

func _initialize() -> void:
	RenderingServer.set_default_clear_color(Color(0.05, 0.05, 0.08))
	var with_param := await _run(true)
	var without_param := await _run(false)
	check(with_param < 100, "with world_origin_parameter the picture stays the same after the shift (%d px differ)" % with_param)
	check(without_param > 2000, "without it the pattern jumps (control, %d px differ)" % without_param)
	print("")
	print("%d failure(s)" % failures)
	quit(1 if failures > 0 else 0)

func _grab() -> Image:
	await RenderingServer.frame_post_draw
	await RenderingServer.frame_post_draw
	return root.get_texture().get_image()

func _diff(a: Image, b: Image) -> int:
	var da := a.get_data()
	var db := b.get_data()
	var n := 0
	var fmt_bytes := da.size() / (a.get_width() * a.get_height())
	for i in range(0, da.size(), fmt_bytes):
		var d := 0
		for k in 3:
			d = maxi(d, absi(da[i + k] - db[i + k]))
		if d > 12:
			n += 1
	return n

func _run(use_param: bool) -> int:
	var world := Node3D.new()
	world.name = "World"
	root.add_child(world)
	var origin := FloatingOrigin.new()
	origin.name = "Origin"
	origin.enabled = false
	if use_param:
		origin.shader_parameter = &"large_world_origin"
	world.add_child(origin)
	var cam := Camera3D.new()
	cam.position = Vector3(BASE, 3, 3)
	cam.look_at_from_position(cam.position, Vector3(BASE, 0, 0), Vector3.UP)
	cam.current = true
	world.add_child(cam)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.05, 0.05, 0.08)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	var we := WorldEnvironment.new()
	we.environment = env
	world.add_child(we)
	var ground := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(12, 8)
	ground.mesh = pm
	var base_mat := StandardMaterial3D.new()
	base_mat.albedo_color = Color(0.6, 0.6, 0.6)
	ground.material_override = base_mat
	var layer := SurfaceLayerMaterial.new()
	layer.albedo = Color(0.2, 0.9, 0.2)
	layer.world_space = true
	layer.direction = Vector3(1, 0, 0)
	layer.coverage = 0.5
	layer.height_blend = 0.0
	layer.sharpness = 2.0
	layer.noise_scale = 0.9
	layer.noise_strength = 1.0
	layer.uv_scale = 1.0
	if use_param:
		layer.world_origin_parameter = &"large_world_origin"
	ground.material_overlay = layer
	ground.position = Vector3(BASE, 0, 0)
	world.add_child(ground)
	for i in 4:
		await process_frame
	var a := await _grab()
	origin.shift_by_cells(Vector3i(1, 0, 0))
	var b := await _grab()
	if "--save" in OS.get_cmdline_user_args():
		a.save_png("/tmp/surf_%s_A.png" % use_param)
		b.save_png("/tmp/surf_%s_B.png" % use_param)
	world.queue_free()
	await process_frame
	return _diff(a, b)
