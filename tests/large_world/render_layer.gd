extends SceneTree
# Checks WorldSpaceLayer3D: a planet 30 000 km away (its own space, 1 unit = 1000 km) is drawn behind the near world.
# Run (window needed, e.g. xvfb-run): godot --path tests/large_world --resolution 640x400 -s render_layer.gd
# Exit code 0 = all good.

var failures := 0

func check(ok: bool, text: String) -> void:
	print(("ok   " if ok else "FAIL ") + text)
	if not ok:
		failures += 1

func _unshaded(c: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.albedo_color = c
	return m

func _grab() -> Image:
	await RenderingServer.frame_post_draw
	await RenderingServer.frame_post_draw
	return root.get_texture().get_image()

func _orange(img: Image) -> int:
	var n := 0
	for y in img.get_height():
		for x in img.get_width():
			var c := img.get_pixel(x, y)
			if c.r > 0.8 and c.g > 0.4 and c.g < 0.8 and c.b < 0.3:
				n += 1
	return n

func _initialize() -> void:
	await _run()
	print("")
	print("%d failure(s)" % failures)
	quit(1 if failures > 0 else 0)

func _run() -> void:
	# Space 1: the planet. Its center is 3e7 m ahead (-Z) of the main world's zero point, 1 unit = 1e6 m.
	var planet_space := WorldSpace3D.new()
	planet_space.space_id = 1
	planet_space.parent_space_id = 0
	planet_space.origin_in_parent = WorldPosition.from_doubles(0, 0, -3.0e7)
	planet_space.unit_scale = 1.0e6
	root.add_child(planet_space)

	var world := Node3D.new()
	world.name = "World"
	root.add_child(world)
	var origin := FloatingOrigin.new()
	origin.name = "Origin"
	origin.enabled = false
	world.add_child(origin)
	var cam := Camera3D.new()
	cam.name = "Camera3D"
	cam.current = true
	world.add_child(cam)
	var env := Environment.new()
	env.background_mode = Environment.BG_CANVAS
	var we := WorldEnvironment.new()
	we.environment = env
	world.add_child(we)
	var box := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = Vector3(4, 4, 1)
	bm.material = _unshaded(Color(0.1, 0.3, 1.0))
	box.mesh = bm
	box.position = Vector3(0, 0, -3)
	world.add_child(box)

	var layer := WorldSpaceLayer3D.new()
	layer.name = "PlanetLayer"
	layer.layer = -10
	layer.space_id = 1
	layer.far_distance = 1000.0
	root.add_child(layer)
	var planet := MeshInstance3D.new()
	var sm := SphereMesh.new()
	sm.radius = 6.4
	sm.height = 12.8
	sm.radial_segments = 64
	sm.rings = 32
	sm.material = _unshaded(Color(1.0, 0.6, 0.1))
	planet.mesh = sm
	layer.add_child(planet)

	for i in 4:
		await process_frame
	check(planet.get_parent() == layer.get_content_root(), "content under the layer moved into the layer's own 3D world")
	check(planet.get_world_3d() != cam.get_world_3d(), "the other space has its own World3D")

	var img := await _grab()
	var cx := img.get_width() / 2
	var cy := img.get_height() / 2
	var c := img.get_pixel(cx, cy)
	check(c.b > 0.8 and c.r < 0.3, "a near object covers the distant planet (center pixel is the blue box)")
	check(_orange(img) == 0, "no planet pixels leak through the near box (%d)" % _orange(img))

	box.position = Vector3(8, 0, -3)
	img = await _grab()
	var n1 := _orange(img)
	var radius_px := img.get_height() / 2.0 * (6.4 / 30.0) / tan(deg_to_rad(37.5))
	var expected := PI * radius_px * radius_px
	print("planet pixels at 30000 km: %d (expected about %d)" % [n1, expected])
	check(n1 > expected * 0.7 and n1 < expected * 1.3, "planet size matches its distance and scale")

	cam.position = Vector3(0, 0, -1.0e7)
	img = await _grab()
	var n2 := _orange(img)
	var radius2 := img.get_height() / 2.0 * (6.4 / 20.0) / tan(deg_to_rad(37.5))
	print("planet pixels after flying 10000 km closer: %d (expected about %d)" % [n2, PI * radius2 * radius2])
	check(n2 > n1 * 1.8 and n2 < n1 * 3.0, "the planet grows when the main camera flies towards it")

	origin.enabled = true
	for i in 6:
		await physics_frame
		await process_frame
	check(origin.origin_cell != Vector3i.ZERO, "the world was shifted back to zero (cell %s)" % [origin.origin_cell])
	check(absf(cam.global_position.z) < 2000.0, "camera is near zero after the shift")
	img = await _grab()
	var n3 := _orange(img)
	print("planet pixels after the origin shift: %d" % n3)
	check(absi(n3 - n2) <= n2 * 0.02 + 4, "the planet does not change when the origin shifts")

	layer.enabled = false
	img = await _grab()
	check(_orange(img) == 0, "disabled layer draws nothing")
