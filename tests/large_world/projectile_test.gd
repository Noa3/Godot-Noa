extends SceneTree
# Checks ProjectileTracer3D and WorldAnchor3D.
# Run: godot --headless --path tests/large_world -s projectile_test.gd   (exit code 0 = all good)

var failures := 0

func check(cond: bool, what: String) -> void:
	if cond:
		print("ok    ", what)
	else:
		failures += 1
		print("FAIL  ", what)

func _wall(world: Node3D, pos: Vector3, size: Vector3) -> StaticBody3D:
	var b := StaticBody3D.new()
	var s := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = size
	s.shape = box
	b.add_child(s)
	b.position = pos
	world.add_child(b)
	return b

func _initialize() -> void:
	await _test_tracer()
	await _test_tracer_far_with_origin()
	await _test_anchor()
	print("")
	print("%d failure(s)" % failures)
	quit(1 if failures > 0 else 0)

func _test_tracer() -> void:
	var world := Node3D.new()
	root.add_child(world)
	var wall := _wall(world, Vector3(0, 0, -2500), Vector3(400, 400, 0.2))
	await physics_frame
	await physics_frame
	var space := world.get_world_3d().direct_space_state
	var t := ProjectileTracer3D.new()
	t.gravity = Vector3.ZERO
	var r := t.trace(space, Vector3(0, 0, 0), Vector3(0, 0, -800))
	check(r.hit, "a fast shot hits the wall")
	check(absf(r.position.z + 2499.9) < 0.01, "hit position is on the wall face: %f" % r.position.z)
	check(absf(r.time - 2499.9 / 800.0) < 0.001, "time of flight: %f" % r.time)
	check(r.collider == wall, "the collider is the wall")
	check(r.normal.is_equal_approx(Vector3(0, 0, 1)), "the normal faces the shooter")

	# With gravity: compare with the formula y = vy*t - g/2*t^2.
	t.gravity = Vector3(0, -9.8, 0)
	var r2 := t.trace(space, Vector3(0, 0, 0), Vector3(0, 5.0, -800))
	var tt: float = r2.time
	var expect_y := 5.0 * tt - 0.5 * 9.8 * tt * tt
	check(r2.hit and absf(r2.position.y - expect_y) < 0.05, "drop follows gravity: y=%f expected %f" % [r2.position.y, expect_y])
	check(r2.segments >= 40, "the flight was cut into pieces (%d)" % r2.segments)

	# Linear drag has an exact answer: x(t) = v/c * (1 - exp(-c t)).
	t.gravity = Vector3.ZERO
	t.drag_linear = 0.2
	t.collision_mask = 0 # nothing to hit
	var r3 := t.trace(space, Vector3.ZERO, Vector3(0, 0, -300), 10.0)
	var exact := 300.0 / 0.2 * (1.0 - exp(-0.2 * 10.0))
	check(not r3.hit and absf(-r3.position.z - exact) / exact < 0.005, "drag matches the formula within 0.5 %%: %f vs %f" % [-r3.position.z, exact])

	# An object in the way is not skipped: a 5 cm thin plate at 1 km, shot at 3000 m/s (50 m per physics step).
	t.drag_linear = 0.0
	t.collision_mask = 0xFFFFFFFF
	var plate := _wall(world, Vector3(0, 0, -1000), Vector3(10, 10, 0.05))
	await physics_frame
	await physics_frame
	var r4 := t.trace(space, Vector3.ZERO, Vector3(0, 0, -3000))
	check(r4.hit and r4.collider == plate, "a thin plate is not tunnelled at 3000 m/s")

	# Excluded bodies are skipped.
	t.exclude = [plate.get_rid()]
	var r5 := t.trace(space, Vector3.ZERO, Vector3(0, 0, -3000))
	check(r5.hit and r5.collider == wall, "exclude skips a body")
	t.exclude = []

	# Step by step, as a bullet in a game would fly.
	t.start(Vector3.ZERO, Vector3(0, 0, -300))
	var hit := false
	var frames := 0
	while not hit and frames < 1000:
		var rr := t.advance(space, 1.0 / 60.0)
		hit = rr.hit
		frames += 1
	check(hit and frames > 150 and frames < 250, "advance() per frame reaches the plate after %d frames" % frames)
	world.queue_free()
	await process_frame

func _test_tracer_far_with_origin() -> void:
	var world := Node3D.new()
	world.name = "World"
	root.add_child(world)
	var origin := FloatingOrigin.new()
	origin.name = "Origin"
	origin.enabled = false
	world.add_child(origin)
	# The world is built around the point (50 km, 0, 0): the wall stands 2 km in front of the shooter.
	var base := 50000.0
	var wall := _wall(world, Vector3(base, 0, -2000), Vector3(100, 100, 0.2))
	await physics_frame
	await physics_frame
	var space := world.get_world_3d().direct_space_state
	var t := ProjectileTracer3D.new()
	t.gravity = Vector3.ZERO
	t.origin = origin
	# First move the world close to zero by hand, like FloatingOrigin does: 49 cells of 1024 m.
	origin.shift_by_cells(Vector3i(49, 0, 0))
	await physics_frame
	await physics_frame
	var start := WorldPosition.from_doubles(base, 0, 0)
	t.start_at(start, Vector3(0, 0, -500))
	var r := t.advance(space, 2.0) # 1000 m
	check(not r.hit, "no hit after 1 km")
	# The world is shifted while the shot flies.
	origin.shift_by_cells(Vector3i(1, 0, 0))
	await physics_frame
	await physics_frame
	var r2 := t.advance(space, 3.0)
	check(r2.hit, "the shot still hits after the world was shifted")
	var expected := WorldPosition.from_doubles(base, 0, -2000.0 + 0.1)
	var err: float = r2.world_position.distance_to(expected)
	check(err < 0.02, "hit position at 50 km is exact to %f m" % err)
	check(absf(r2.distance - 1999.9) < 0.02, "distance is 1999.9 m: %f" % r2.distance)
	world.queue_free()
	await process_frame

func _test_anchor() -> void:
	var world := Node3D.new()
	world.name = "World"
	root.add_child(world)
	var origin := FloatingOrigin.new()
	origin.name = "Origin"
	origin.enabled = false
	world.add_child(origin)
	var a := Node3D.new()
	a.position = Vector3(300, 5, -200)
	world.add_child(a)
	var anchor_a := WorldAnchor3D.new()
	anchor_a.mode = WorldAnchor3D.MODE_SEND
	a.add_child(anchor_a)
	origin.shift_by_cells(Vector3i(7, 0, -3)) # a is now 7 cells away from where it was
	await physics_frame
	await physics_frame
	var abs_a := anchor_a.world_position.to_doubles()
	# The object is at (300 - 7*1024, ...) locally and at (300, 5, -200) in the world: the anchor stores the world position.
	check(is_equal_approx(abs_a[0], 300.0) and is_equal_approx(abs_a[1], 5.0) and is_equal_approx(abs_a[2], -200.0), "sender stores the world position: %s" % str(abs_a))

	# Another peer: its own world with a different origin cell.
	var world2 := Node3D.new()
	world2.name = "World2"
	root.add_child(world2)
	var origin2 := FloatingOrigin.new()
	origin2.name = "Origin"
	origin2.enabled = false
	origin2.origin_cell = Vector3i(2, 0, 0)
	world2.add_child(origin2)
	var b := Node3D.new()
	world2.add_child(b)
	var anchor_b := WorldAnchor3D.new()
	anchor_b.mode = WorldAnchor3D.MODE_RECEIVE
	anchor_b.origin = NodePath("../../Origin")
	b.add_child(anchor_b)
	# What a MultiplayerSynchronizer does: copy the three plain properties.
	anchor_b.space_id = anchor_a.space_id
	anchor_b.cell = anchor_a.cell
	anchor_b.offset = anchor_a.offset
	await physics_frame
	await physics_frame
	check(b.global_position.is_equal_approx(Vector3(300.0 - 2 * 1024.0, 5.0, -200.0)), "receiver puts the object at the right place: %s" % str(b.global_position))
	check(WorldPosition.from_bytes(anchor_a.world_position.to_bytes()).is_equal(anchor_a.world_position), "bytes round trip of the anchor position")
	world.queue_free()
	world2.queue_free()
