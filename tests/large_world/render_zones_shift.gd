extends SceneTree
# Renders a FogZone3D or a SmokeCloud3D 1.5 km from the zero point, moves the whole world by one cell with a
# FloatingOrigin and compares the picture before (A) and after (B) the shift. A rigid shift must not change the picture.
# Exit code 0 = all good.
# Run (window needed, e.g. xvfb-run): godot --path tests/large_world --resolution 640x400 -s render_zones_shift.gd

const BASE := 1500.0

var failures := 0

func check(ok: bool, text: String) -> void:
	print(("ok   " if ok else "FAIL ") + text)
	if not ok:
		failures += 1

func _initialize() -> void:
	RenderingServer.set_default_clear_color(Color(0.05, 0.05, 0.08))
	for case_name in ["fogzone", "smoke"]:
		var control := await _run(case_name, true)
		var shifted := await _run(case_name, false)
		print("%s: no shift (control) %d px differ, shift %d px differ" % [case_name, control, shifted])
		check(control < 60, "%s: the picture is steady without a shift (%d px differ)" % [case_name, control])
		check(shifted < 60, "%s: the picture stays the same after the shift (%d px differ)" % [case_name, shifted])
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

func _run(case_name: String, no_shift: bool) -> int:
	var world := Node3D.new()
	world.name = "World"
	root.add_child(world)
	var origin := FloatingOrigin.new()
	origin.name = "Origin"
	origin.enabled = false
	world.add_child(origin)
	var cam := Camera3D.new()
	cam.name = "Camera3D"
	cam.position = Vector3(BASE, 1.5, 7)
	cam.look_at_from_position(cam.position, Vector3(BASE, 1.0, 0), Vector3.UP)
	cam.current = true
	world.add_child(cam)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.05, 0.05, 0.08)
	var we := WorldEnvironment.new()
	we.environment = env
	world.add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	world.add_child(sun)
	var wall := MeshInstance3D.new()
	var q := QuadMesh.new()
	q.size = Vector2(16, 6)
	wall.mesh = q
	var wm := StandardMaterial3D.new()
	wm.albedo_color = Color(0.5, 0.5, 0.55)
	wall.material_override = wm
	wall.position = Vector3(BASE, 3, -5)
	world.add_child(wall)
	var floor_mesh := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(30, 30)
	floor_mesh.mesh = pm
	floor_mesh.position = Vector3(BASE, 0, 0)
	world.add_child(floor_mesh)

	if case_name == "fogzone":
		var zone := FogZone3D.new()
		zone.name = "Fog"
		zone.size = Vector3(16, 6, 12)
		zone.preset = FogZone3D.PRESET_MORNING_MIST
		zone.density = 0.2
		zone.noise_amount = 0.9
		zone.noise_speed = 0.0 # the noise must not move by itself
		zone.position = Vector3(BASE, 3, -1)
		world.add_child(zone)
		for i in 10:
			await process_frame
	else:
		var smoke := SmokeCloud3D.new()
		smoke.name = "Smoke"
		smoke.size = Vector3(10, 4, 8)
		smoke.volume = 60.0
		smoke.auto_start = false
		smoke.lifetime = 0.0
		smoke.noise_speed = 0.0
		smoke.position = Vector3(BASE, 1.0, -1)
		world.add_child(smoke)
		smoke.start()
		await create_timer(6.0).timeout
	var a := await _grab()
	if not no_shift:
		origin.shift_by_cells(Vector3i(1, 0, 0))
	var b := await _grab()
	world.queue_free()
	await process_frame
	return _diff(a, b)
