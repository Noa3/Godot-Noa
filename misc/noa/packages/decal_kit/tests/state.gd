extends SceneTree
## Decal trail with a SurfaceStateMap. Needs a build with the module surface_state (the fork's template or editor):
##   godot --headless --path misc/noa/packages/decal_kit -s tests/state.gd   (Forward+ and a GPU or lavapipe, so no --headless there)
## Prints "RESULT: PASS" or "RESULT: FAIL".

var failures := 0


func check(ok: bool, what: String) -> void:
	print(("ok   " if ok else "FAIL ") + what)
	if not ok:
		failures += 1


func _initialize() -> void:
	await process_frame
	if not ClassDB.class_exists(&"SurfaceStateMap"):
		print("no SurfaceStateMap in this build, nothing to test")
		quit(0)
		return
	var root3d := Node3D.new()
	root.add_child(root3d)
	var lib := DecalLibrary.new()
	var image := Image.create_empty(4, 4, false, Image.FORMAT_RGBA8)
	image.fill(Color(0.5, 0.2, 0.2, 1.0))
	var style := DecalStyle.new()
	style.variants.append(DecalVariant.from_textures(ImageTexture.create_from_image(image)))
	style.size_min = 0.2
	style.size_max = 0.2
	lib.add(&"footprint", style)
	DecalManager._instance = null
	var manager := DecalManager.new()
	manager.library = lib
	manager.follow_surface_weather = false
	root3d.add_child(manager)
	var ground := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(400.0, 1.0, 400.0)
	shape.shape = box
	shape.position = Vector3(0, -0.5, 0)
	ground.add_child(shape)
	root3d.add_child(ground)
	var walker := Node3D.new()
	root3d.add_child(walker)
	var map := SurfaceStateMap.new()
	map.auto_advance = false
	walker.add_child(map)
	var trail := DecalTrail3D.new()
	trail.spacing = 1.0
	trail.side_offset = 0.2
	walker.add_child(trail)
	for i in 60:
		if map.is_ready():
			break
		await process_frame
	check(map.is_ready(), "map is ready")
	var stamped := [0]
	trail.stamped_state.connect(func(_p): stamped[0] += 1)
	await physics_frame
	await physics_frame
	for i in 30:
		walker.position.x += 0.25
		await physics_frame
	check(stamped[0] >= 6, "footprints went into the map (%d)" % stamped[0])
	check(manager.count_of(&"footprint") == 0, "no decals where the map covers the ground (%d)" % manager.count_of(&"footprint"))
	map.flush()
	var img: Image = map.get_state_image(1, 0)
	var cell: float = map.get_level_cell(1)
	var size: int = map.get_level_size(1)
	var deepest := 0.0
	for x in range(0, size, 2):
		for z in range(0, size, 2):
			deepest = minf(deepest, img.get_pixel(x, z).r)
	check(deepest < -0.008, "the map holds prints about 1 cm deep (deepest %.4f m)" % deepest)
	# Far outside the window: decals as before.
	var far := Node3D.new()
	far.position = Vector3(150, 0, 0)
	root3d.add_child(far)
	var far_trail := DecalTrail3D.new()
	far_trail.spacing = 1.0
	far.add_child(far_trail)
	await physics_frame
	await physics_frame
	for i in 20:
		far.position.x += 0.25
		await physics_frame
	check(manager.count_of(&"footprint") >= 3, "outside the window the trail still makes decals (%d)" % manager.count_of(&"footprint"))
	# Switched off: decals even inside the window.
	trail.use_surface_state = false
	var before := manager.count_of(&"footprint")
	for i in 12:
		walker.position.x += 0.25
		await physics_frame
	check(manager.count_of(&"footprint") > before, "use_surface_state off: decals again")
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)
