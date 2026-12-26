extends SceneTree
# Checks that the optional packages Spline Kit and Decal Kit survive a FloatingOrigin shift: a trail, a footprint
# trail and a tyre ribbon that are being drawn while the world is moved must go on without a jump.
# Run with tools/godot-noa/test_large_world_packages.sh (it builds a project with the two packages).
# Exit code 0 = all good.

const BASE := 1500.0

var failures := 0

func check(ok: bool, text: String) -> void:
	print(("ok   " if ok else "FAIL ") + text)
	if not ok:
		failures += 1

func _initialize() -> void:
	await _run()
	print("")
	print("%d failure(s)" % failures)
	quit(1 if failures > 0 else 0)

func _ground(world: Node3D) -> StaticBody3D:
	var body := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(600, 1.0, 600)
	shape.shape = box
	shape.position = Vector3(0, -0.5, 0)
	body.add_child(shape)
	body.position = Vector3(BASE, 0, 0)
	world.add_child(body)
	return body

func _tex() -> ImageTexture:
	var image := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	image.fill(Color(0.4, 0.2, 0.2, 1.0))
	return ImageTexture.create_from_image(image)

func _run() -> void:
	var world := Node3D.new()
	world.name = "World"
	root.add_child(world)
	var origin := FloatingOrigin.new()
	origin.name = "Origin"
	origin.enabled = false
	world.add_child(origin)
	var cam := Camera3D.new()
	cam.position = Vector3(BASE, 5, 5)
	cam.current = true
	world.add_child(cam)
	_ground(world)

	# Spline Kit: a trail behind a moving node, and a line in world space.
	var mover := Node3D.new()
	mover.name = "Mover"
	mover.position = Vector3(BASE, 0.5, 0)
	world.add_child(mover)
	var trail := RibbonTrail3D.new()
	trail.min_vertex_distance = 0.5
	mover.add_child(trail)
	var line := RibbonLine3D.new()
	line.use_world_space = true
	line.positions = PackedVector3Array([Vector3(BASE, 0, 3), Vector3(BASE + 10, 0, 3), Vector3(BASE + 20, 2, 3)])
	world.add_child(line)

	# Decal Kit: footprints and a tyre ribbon.
	DecalManager._instance = null
	var lib := DecalLibrary.new()
	var foot := DecalStyle.new()
	foot.variants.append(DecalVariant.from_textures(_tex()))
	foot.size_min = 0.3
	foot.size_max = 0.3
	foot.mode = DecalStyle.Mode.PROJECTED
	lib.add(&"footprint", foot)
	var ribbon_style := RibbonStyle.new()
	ribbon_style.albedo = _tex()
	ribbon_style.width = 0.4
	ribbon_style.tile_length = 2.0
	ribbon_style.sample_spacing = 0.25
	ribbon_style.fade_in_length = 1.0
	ribbon_style.fade_out_length = 1.0
	ribbon_style.lifetime = 60.0
	ribbon_style.fade_out = 2.0
	lib.add_ribbon(&"tyre", ribbon_style)
	var manager := DecalManager.new()
	manager.library = lib
	manager.follow_surface_weather = false
	world.add_child(manager)
	var walker := Node3D.new()
	walker.position = Vector3(BASE, 0.0, -5)
	world.add_child(walker)
	var steps := DecalTrail3D.new()
	steps.spacing = 1.0
	walker.add_child(steps)
	var car := Node3D.new()
	car.position = Vector3(BASE, 0.3, 5)
	world.add_child(car)
	var tyre := DecalRibbon3D.new()
	car.add_child(tyre)

	for i in 4:
		await physics_frame
	var made_before := 0
	for i in 40:
		mover.position.x += 0.5
		walker.position.x += 0.25
		car.position.x += 0.1
		await physics_frame
	made_before = manager.count_of(&"footprint")
	var drive_before := tyre.get_current_strand().get_length() if tyre.get_current_strand() != null else -1.0

	origin.shift_by_cells(Vector3i(1, 0, 0))
	var shift_x := -1024.0
	check(absf(mover.global_position.x - (BASE + 20.0 + shift_x)) < 0.01, "the world was shifted (mover at %s)" % [mover.global_position])

	for i in 40:
		mover.position.x += 0.5
		walker.position.x += 0.25
		car.position.x += 0.1
		await physics_frame
	var points: PackedVector3Array = trail._points
	var maxseg := 0.0
	for i in range(1, points.size()):
		maxseg = maxf(maxseg, points[i].distance_to(points[i - 1]))
	check(points.size() > 30 and maxseg < 1.5, "RibbonTrail3D: no jump in the trail (longest segment %.2f m, %d points)" % [maxseg, points.size()])
	check(absf(points[points.size() - 1].x - mover.global_position.x) < 1.0, "RibbonTrail3D: the head is at the moving node")
	var line_box := line.global_transform * line.get_aabb()
	check(absf(line_box.position.x - (BASE + shift_x)) < 0.5, "RibbonLine3D in world space moved with the world (x %.1f)" % line_box.position.x)

	var made_after := manager.count_of(&"footprint")
	check(made_before >= 8, "DecalTrail3D: footprints before the shift (%d)" % made_before)
	check(made_after - made_before >= 8 and made_after - made_before <= 12, "DecalTrail3D: the shift does not stamp a line of footprints (%d new for 10 m)" % (made_after - made_before))
	var far := 0
	for d in manager.get_decals():
		if absf(d.global_position.x - walker.global_position.x) > 20.0:
			far += 1
	check(far == 0, "DecalTrail3D: all footprints lie along the walked way (%d far away)" % far)

	var strand = tyre.get_current_strand()
	check(strand != null, "DecalRibbon3D: the ribbon is still being drawn")
	if strand != null:
		var drove := strand.get_length()
		check(drove > drive_before and drove < 9.0, "DecalRibbon3D: length matches the 8 m driven (%.2f m, %.2f before the shift)" % [drove, drive_before])
		var worst := 0.0
		for section in strand.sections:
			if section.node != null:
				worst = maxf(worst, absf(section.node.global_position.x - car.global_position.x))
		check(worst < 20.0, "DecalRibbon3D: the sections lie along the way (farthest %.1f m from the car)" % worst)
