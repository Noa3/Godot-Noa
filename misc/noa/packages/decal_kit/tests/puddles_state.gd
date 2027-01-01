extends SceneTree
## DecalPuddles3D with a SurfaceStateMap. Needs a build with the module surface_state (the fork's template or editor):
##   godot --path misc/noa/packages/decal_kit -s tests/puddles_state.gd   (Forward+ and a GPU or lavapipe, so no --headless there)
## Prints "RESULT: PASS" or "RESULT: FAIL".

var failures := 0


func check(ok: bool, what: String) -> void:
	print(("ok   " if ok else "FAIL ") + what)
	if not ok:
		failures += 1


func plain_style() -> DecalStyle:
	# The example puddle style needs FastNoiseLite, which the small test build leaves out.
	var image := Image.create_empty(8, 8, false, Image.FORMAT_RGBA8)
	image.fill(Color(0.2, 0.3, 0.4, 1.0))
	var style := DecalStyle.new()
	style.variants.append(DecalVariant.from_textures(ImageTexture.create_from_image(image)))
	return style


func visible_count(node: Node) -> int:
	var n := 0
	for child in node.get_children():
		if child is Decal and (child as Decal).visible:
			n += 1
	return n


func wait_for(callable: Callable, frames := 400) -> bool:
	for i in frames:
		if callable.call():
			return true
		await process_frame
	return callable.call()


func _initialize() -> void:
	await process_frame
	if not ClassDB.class_exists(&"SurfaceStateMap"):
		print("no SurfaceStateMap in this build, nothing to test")
		quit(0)
		return
	var root3d := Node3D.new()
	root.add_child(root3d)
	for x in [0.0, 300.0]:
		var ground := StaticBody3D.new()
		var shape := CollisionShape3D.new()
		var box := BoxShape3D.new()
		box.size = Vector3(60.0, 1.0, 60.0)
		shape.shape = box
		shape.position = Vector3(x, -0.5, 0)
		ground.add_child(shape)
		root3d.add_child(ground)
	var walker := Node3D.new()
	root3d.add_child(walker)
	var map := SurfaceStateMap.new()
	map.auto_advance = false
	map.step_rate = 1.0
	map.infiltration = 0.0
	map.evaporation = 0.0
	map.flow = 0.0
	map.rain_depth_rate = 0.0003
	walker.add_child(map)
	await physics_frame
	var near := DecalPuddles3D.new()
	near.style = plain_style()
	near.extents = Vector2(14.0, 14.0)
	near.puddle_count = 30
	near.follow_weather = false
	near.wetness = 1.0
	near.state_interval = 0.1
	root3d.add_child(near)
	var far := DecalPuddles3D.new()
	far.style = plain_style()
	far.position = Vector3(300, 0, 0)
	far.extents = Vector2(14.0, 14.0)
	far.puddle_count = 30
	far.follow_weather = false
	far.wetness = 1.0
	far.state_interval = 0.1
	root3d.add_child(far)
	for i in 3:
		await physics_frame
	for i in 120:
		if map.is_ready():
			break
		await process_frame
	check(map.is_ready(), "map is ready")
	check(near.get_puddle_count() > 5 and far.get_puddle_count() > 5, "puddles scattered (%d, %d)" % [near.get_puddle_count(), far.get_puddle_count()])
	# Dry map: the weather says full, the map says nothing, and the map wins inside its window.
	var dry := await wait_for(func(): return visible_count(near) == 0)
	check(dry, "dry map: no puddle inside the window shows (%d of %d)" % [visible_count(near), near.get_puddle_count()])
	check(visible_count(far) == far.get_puddle_count(), "outside the window the puddles keep following the weather (%d of %d)" % [visible_count(far), far.get_puddle_count()])
	# Rain: standing water appears in the map and the puddles fill.
	map.rain = 1.0
	for i in 60:
		map.advance(1.0)
	map.rain = 0.0
	map.flush()
	var wet := await wait_for(func(): return visible_count(near) == near.get_puddle_count())
	check(wet, "after rain every puddle inside the window shows (%d of %d)" % [visible_count(near), near.get_puddle_count()])
	# Switched off: the weather again.
	near.use_surface_state = false
	near.wetness = 0.0
	await process_frame
	check(visible_count(near) == 0, "use_surface_state off: the weather decides (dry)")
	near.use_surface_state = true
	var back := await wait_for(func(): return visible_count(near) == near.get_puddle_count())
	check(back, "switched on again: the map's water shows")
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)
