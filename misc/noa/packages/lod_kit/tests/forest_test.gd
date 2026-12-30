extends SceneTree
## The shared impostor build of LodForest must draw exactly what the per-model build draws, with fewer
## MultiMeshes, and fall back when the atlas does not fit. Needs a renderer (software Vulkan is enough):
##   godot --rendering-driver vulkan --path misc/noa/packages/lod_kit -s tests/forest_test.gd

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
	print(("ok:   " if ok else "FAIL: "), what)


func _model(height: float, color: Color) -> Node3D:
	var n := Node3D.new()
	var crown := MeshInstance3D.new()
	var c := CylinderMesh.new()
	c.top_radius = 0.0
	c.bottom_radius = height * 0.25
	c.height = height * 0.8
	var m := StandardMaterial3D.new()
	m.albedo_color = color
	c.material = m
	crown.mesh = c
	crown.position.y = height * 0.5
	n.add_child(crown)
	return n


func _initialize() -> void:
	if DisplayServer.get_name() == "headless":
		print("SKIP: needs a renderer")
		quit(0)
		return
	await process_frame
	LodGlobals.declare()
	var roots: Array[Node3D] = [_model(10.0, Color(0.1, 0.45, 0.15)), _model(16.0, Color(0.3, 0.5, 0.1)), _model(7.0, Color(0.5, 0.4, 0.1))]
	for r in roots:
		root.add_child(r)
	var atlas: ImpostorAtlas = await ImpostorBaker.bake(root, roots, 4, 32, 1, Callable(), {"depth": false})
	var near: Array[Mesh] = []
	var heights := [10.0, 16.0, 7.0]
	for i in 3:
		near.append(LodForest.convert_mesh((roots[i].get_child(0) as MeshInstance3D).mesh, heights[i]))
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	var transforms: Array[Transform3D] = []
	var variants := PackedInt32Array()
	for i in 900:
		var t := Transform3D(Basis.from_euler(Vector3(0, rng.randf() * TAU, 0)).scaled(Vector3.ONE * rng.randf_range(0.8, 1.3)),
				Vector3(rng.randf_range(0, 600), 0, rng.randf_range(0, 600)))
		transforms.append(t)
		variants.append(rng.randi() % 3)
	var camera_at := Vector3(300, 12, -60)
	var look_at := Vector3(300, 8, 300)
	var shots := {}
	var counts := {}
	for mode in ["per model", "shared", "fallback"]:
		var viewport := SubViewport.new()
		viewport.size = Vector2i(320, 180)
		viewport.world_3d = World3D.new()
		viewport.msaa_3d = Viewport.MSAA_DISABLED
		viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
		var env := Environment.new()
		env.background_mode = Environment.BG_COLOR
		env.background_color = Color(0.5, 0.6, 0.8)
		viewport.world_3d.environment = env
		var camera := Camera3D.new()
		viewport.add_child(camera)
		var sun := DirectionalLight3D.new()
		sun.rotation_degrees = Vector3(-50, 30, 0)
		viewport.add_child(sun)
		var forest := LodForest.new()
		forest.atlas = atlas
		forest.near_meshes = near
		forest.switch_start = 40.0
		forest.switch_end = 60.0
		forest.far_start = 0.0
		forest.far_end = 0.0
		forest.near_casts_shadows = false
		forest.shared_impostor_batches = mode != "per model"
		if mode == "fallback":
			forest.max_shared_pages = 0
		viewport.add_child(forest)
		root.add_child(viewport)
		camera.look_at_from_position(camera_at, look_at)
		forest.build(transforms, variants)
		LodGlobals.set_camera(camera_at)
		for i in 6:
			await RenderingServer.frame_post_draw
		shots[mode] = viewport.get_texture().get_image()
		counts[mode] = forest.get_multimesh_count()
		print("%-9s %4d MultiMeshes, %d chunks, shared possible: %s" % [mode, counts[mode], forest.get_chunk_count(), forest.can_share_impostors()])
		viewport.queue_free()
		await process_frame
	# nothing drawn at all (a shader that fails to compile draws nothing) must not pass as "equal"
	for mode: String in shots:
		var drawn := _drawn(shots[mode])
		print("%-9s %d pixels differ from the background" % [mode, drawn])
		check(drawn > 500, "%s build draws something (%s renderer)" % [mode, RenderingServer.get_current_rendering_method()])
	check(counts["shared"] < counts["per model"], "the shared build uses fewer MultiMeshes")
	check(counts["fallback"] == counts["per model"], "an atlas that does not fit falls back to the per-model build")
	var diff_shared := _diff(shots["per model"], shots["shared"])
	var diff_fallback := _diff(shots["per model"], shots["fallback"])
	print("pixels that differ: shared %d, fallback %d of %d" % [diff_shared, diff_fallback, 320 * 180])
	check(diff_shared <= 10, "shared build draws the same picture (at most 10 of 57600 pixels may differ, depth ties)")
	check(diff_fallback <= 10, "fallback draws the same picture")
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func _drawn(image: Image) -> int:
	var background := Color(0.5, 0.6, 0.8)
	var n := 0
	for y in image.get_height():
		for x in image.get_width():
			var c := image.get_pixel(x, y)
			if absf(c.r - background.r) + absf(c.g - background.g) + absf(c.b - background.b) > 0.1:
				n += 1
	return n


func _diff(a: Image, b: Image) -> int:
	var n := 0
	for y in a.get_height():
		for x in a.get_width():
			var ca := a.get_pixel(x, y)
			var cb := b.get_pixel(x, y)
			if absf(ca.r - cb.r) + absf(ca.g - cb.g) + absf(ca.b - cb.b) > 0.02:
				n += 1
	return n
