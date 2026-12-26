extends SceneTree
# Checks WorldStreamer3D and CellSource: loading and unloading cells around observers, hysteresis, several observers
# (players on a server), levels (full cell / stand-in), origin shifts, and the address scheme with a fake ContentPacks.
# Run: godot --headless --path tests/large_world -s stream_test.gd   (exit code 0 = all good)
# In a build without the content packs module the test registers a fake ContentPacks singleton; --empty-singleton
# registers an empty one instead and runs the checks that are used when the real module is in the build.

var failures := 0
var loaded_signals := 0
var unloaded_signals := 0
var failed_signals := 0

func check(ok: bool, text: String) -> void:
	print(("ok   " if ok else "FAIL ") + text)
	if not ok:
		failures += 1

class FakeOp extends RefCounted:
	signal completed
	var result: Variant = null
	var ok := true
	func succeeded() -> bool:
		return ok
	func get_progress() -> float:
		return 1.0
	func cancel() -> void:
		pass

class FakeContentPacks extends Object:
	var addresses := {}
	var released := 0
	var requested := 0
	func has_address(address: String) -> bool:
		return addresses.has(address)
	func load_asset(address: String) -> Object:
		requested += 1
		var op := FakeOp.new()
		op.result = load(addresses[address])
		op.completed.emit.call_deferred()
		return op
	func release(_op: Object) -> void:
		released += 1

func _make_cells() -> void:
	DirAccess.make_dir_recursive_absolute("user://cells")
	for x in range(-3, 15):
		for z in range(-3, 10):
			for level in 2:
				var n := Node3D.new()
				n.set_meta("level", level)
				n.set_meta("cell", Vector3i(x, 0, z))
				var ps := PackedScene.new()
				ps.pack(n)
				ResourceSaver.save(ps, "user://cells/cell_%d_0_%d_%d.tscn" % [x, z, level])
				n.free()

func _wait_idle(streamer: WorldStreamer3D) -> void:
	for i in 240:
		await process_frame
		if streamer.is_idle():
			break
	await process_frame
	await process_frame

func _initialize() -> void:
	await _run()
	print("")
	print("%d failure(s)" % failures)
	quit(1 if failures > 0 else 0)

func _run() -> void:
	_make_cells()
	var stand_in: FakeContentPacks = null
	if "--empty-singleton" in OS.get_cmdline_user_args():
		stand_in = FakeContentPacks.new()
		Engine.register_singleton("ContentPacks", stand_in)
	var world := Node3D.new()
	world.name = "World"
	root.add_child(world)
	var origin := FloatingOrigin.new()
	origin.name = "Origin"
	origin.enabled = false
	world.add_child(origin)
	var player := Node3D.new()
	player.name = "Player"
	world.add_child(player)
	origin.target = origin.get_path_to(player) if false else NodePath("../Player")

	var src := CellSource.new()
	src.template = "user://cells/cell_{x}_{y}_{z}_{level}.tscn"
	check(src.resolve(0, Vector3i(2, 0, -1), 1) == "user://cells/cell_2_0_-1_1.tscn", "CellSource fills the template")

	var st := WorldStreamer3D.new()
	st.name = "Streamer"
	st.source = src
	st.cell_size = 100.0
	st.load_distance = 150.0
	st.unload_distance = 250.0
	st.update_interval = 0.0
	st.max_concurrent_loads = 8
	st.max_instances_per_frame = 8
	st.camera_observer = false
	world.add_child(st)
	st.cell_loaded.connect(func(_c, _n): loaded_signals += 1)
	st.cell_unloaded.connect(func(_c): unloaded_signals += 1)
	st.cell_load_failed.connect(func(_c, _m): failed_signals += 1)

	# One observer at the zero point: the 16 cells within 150 m.
	st.set_observer("a", WorldPosition.from_doubles(0, 0, 0))
	await _wait_idle(st)
	check(st.get_loaded_cells().size() == 16, "cells within the load distance are loaded (%d)" % st.get_loaded_cells().size())
	var n := st.get_cell_node(Vector3i(1, 0, -2))
	check(n != null and n.position.is_equal_approx(Vector3(100, 0, -200)), "a cell sits at its corner (%s)" % [n.position if n else null])
	check(n != null and n.get_meta("level") == 0 and n.get_meta("cell") == Vector3i(1, 0, -2), "the right scene is in the right cell")
	check(loaded_signals == 16 and failed_signals == 0, "cell_loaded fired for each cell")

	# Move away: cells at the border stay (hysteresis), the far ones go.
	st.set_observer("a", WorldPosition.from_doubles(400, 0, 0))
	await _wait_idle(st)
	check(st.is_cell_loaded(Vector3i(1, 0, 0)), "a cell just outside the load distance stays (hysteresis)")
	check(not st.is_cell_loaded(Vector3i(0, 0, 0)) and not st.is_cell_loaded(Vector3i(-2, 0, 0)), "far cells are unloaded")
	check(st.is_cell_loaded(Vector3i(4, 0, 0)) and st.is_cell_loaded(Vector3i(5, 0, 1)), "cells around the new place are loaded")
	check(not world.has_node("Cell_0_0_0"), "unloaded cell nodes leave the tree")

	# A second observer: the union stays loaded.
	st.set_observer("b", WorldPosition.from_doubles(-100, 0, 0))
	await _wait_idle(st)
	check(st.is_cell_loaded(Vector3i(4, 0, 0)) and st.is_cell_loaded(Vector3i(-2, 0, 0)), "two observers keep both surroundings loaded")
	st.remove_observer("b")
	await _wait_idle(st)
	check(not st.is_cell_loaded(Vector3i(-2, 0, 0)) and st.is_cell_loaded(Vector3i(4, 0, 0)), "removing an observer releases its cells")

	# Stand-ins for distant cells and upgrade when coming closer.
	st.clear_observers()
	await _wait_idle(st)
	check(st.get_loaded_cells().size() == 0, "no observers, nothing loaded")
	st.proxy_distance = 350.0
	st.set_observer("a", WorldPosition.from_doubles(0, 0, 0))
	await _wait_idle(st)
	var near := st.get_cell_node(Vector3i(0, 0, 0))
	var far := st.get_cell_node(Vector3i(3, 0, 0))
	check(near != null and near.get_meta("level") == 0, "near cell is the full cell")
	check(far != null and far.get_meta("level") == 1, "distant cell is the stand-in (level 1)")
	st.set_observer("a", WorldPosition.from_doubles(250, 0, 0))
	await _wait_idle(st)
	far = st.get_cell_node(Vector3i(3, 0, 0))
	check(far != null and far.get_meta("level") == 0, "the stand-in becomes the full cell when the observer comes closer")
	check(st.get_pending_count() == 0, "no requests left over")
	st.proxy_distance = 0.0
	st.clear_observers()
	await _wait_idle(st)

	# Tracking a node together with a FloatingOrigin shift.
	origin.enabled = true
	player.position = Vector3.ZERO
	st.track_node("player", player)
	await _wait_idle(st)
	var before := st.get_loaded_cells().size()
	player.position = Vector3(1200, 0, 0)
	for i in 8:
		await physics_frame
		await process_frame
	await _wait_idle(st)
	check(origin.origin_cell != Vector3i.ZERO, "the origin shifted (cell %s)" % [origin.origin_cell])
	var abs_ok := true
	var count_checked := 0
	for c in st.get_loaded_cells():
		var node := st.get_cell_node(c)
		if node == null:
			continue
		var wp := origin.to_world_position(node.position)
		var d := wp.relative_to(WorldPosition.from_doubles(c.x * 100.0, 0, c.z * 100.0))
		count_checked += 1
		if d.length() > 0.01:
			abs_ok = false
	check(abs_ok and count_checked > 0, "after the shift every loaded cell is still at its absolute place (%d cells)" % count_checked)
	check(st.get_loaded_cells().size() == before, "the same number of cells around the player after moving 1200 m (%d vs %d)" % [st.get_loaded_cells().size(), before])
	check(st.is_cell_loaded(st.world_to_cell(origin.to_world_position(player.position))), "the cell under the player is loaded")

	# Address scheme without and with a ContentPacks singleton.
	st.remove_observer("player")
	st.clear_observers()
	await _wait_idle(st)
	check(st.get_loaded_cells().size() == 0, "everything unloaded")
	var addr := CellSource.new()
	addr.scheme = CellSource.SCHEME_ADDRESS
	addr.template = "world/cell_{x}_{z}_{level}"
	st.source = addr
	var has_real := Engine.has_singleton("ContentPacks")
	st.set_observer("a", WorldPosition.from_doubles(0, 0, 0))
	st.refresh()
	await process_frame
	if has_real:
		# The content packs module is in this build: its singleton answers. Addresses it does not know are empty cells.
		await _wait_idle(st)
		check(st.get_pending_count() == 0 and failed_signals == 0, "address scheme with the real ContentPacks: unknown addresses are empty cells, no failures")
		var cells_real := st.get_loaded_cells().size()
		check(cells_real == 16, "address scheme with the real ContentPacks marks the 16 cells in reach (%d)" % cells_real)
		st.set_observer("a", WorldPosition.from_doubles(5000, 0, 0))
		await _wait_idle(st)
		check(not st.is_cell_loaded(Vector3i(0, 0, 0)), "cells leave again")
		if stand_in:
			Engine.unregister_singleton("ContentPacks")
			stand_in.free()
		return
	check(st.get_loaded_cells().size() == 0 and st.get_pending_count() == 0, "address scheme without ContentPacks loads nothing (and reports it)")
	var fake := FakeContentPacks.new()
	for x in range(-3, 4):
		for z in range(-3, 4):
			fake.addresses["world/cell_%d_%d_0" % [x, z]] = "user://cells/cell_%d_0_%d_0.tscn" % [x, z]
	Engine.register_singleton("ContentPacks", fake)
	st.refresh()
	await _wait_idle(st)
	check(st.get_loaded_cells().size() == 16 and fake.requested == 16, "address scheme loads through ContentPacks (%d cells, %d requests)" % [st.get_loaded_cells().size(), fake.requested])
	check(st.get_cell_node(Vector3i(-2, 0, 1)) != null, "address cell instantiated")
	st.set_observer("a", WorldPosition.from_doubles(5000, 0, 0))
	await _wait_idle(st)
	check(fake.released >= 16, "unloaded cells are released in ContentPacks (%d)" % fake.released)
	Engine.unregister_singleton("ContentPacks")
	fake.free()
