extends SceneTree
# Checks WorldPosition and FloatingOrigin.
# Run: godot --headless --path tests/large_world -s shift_test.gd   (exit code 0 = all good)

var failures := 0
var shifts: Array = []

func check(cond: bool, what: String) -> void:
	if cond:
		print("ok    ", what)
	else:
		failures += 1
		print("FAIL  ", what)

func _on_shifted(shift: Vector3, cells: Vector3i) -> void:
	shifts.append([shift, cells])

class Listener extends Node3D:
	var got := []
	func apply_world_shift(offset: Vector3) -> void:
		got.append(offset)

func _initialize() -> void:
	_test_world_position()
	await _test_origin()
	await _test_long_flight()
	print("")
	print("%d failure(s)" % failures)
	quit(1 if failures > 0 else 0)

func _test_world_position() -> void:
	var cs := WorldPosition.get_cell_size()
	check(cs == 1024.0, "cell size is 1024 by default")
	var a := WorldPosition.from_doubles(12345678.123, -5.0, 0.25)
	var b := WorldPosition.from_doubles(12345678.623, -5.0, 0.25)
	check(absf(a.offset.x) <= cs * 0.5, "offset stays inside the cell")
	check(a.to_doubles()[0] == 12345678.123 or absf(a.to_doubles()[0] - 12345678.123) < 0.0005, "doubles survive the split (error < 0.5 mm at 12000 km)")
	# The difference of two nearby points far away must be exact, a plain Vector3 could not do this.
	var rel := b.relative_to(a)
	check(absf(rel.x - 0.5) < 0.001, "relative_to is exact far from zero (got %f)" % rel.x)
	var plain := Vector3(12345678.623, 0, 0) - Vector3(12345678.123, 0, 0)
	print("      (plain Vector3 gives %f)" % plain.x)
	check(absf(a.distance_to(b) - 0.5) < 0.001, "distance_to")
	var m := a.moved_by(Vector3(2000.0, 0, 0))
	check(m.cell.x == a.cell.x + 2 or m.cell.x == a.cell.x + 1, "moved_by moves into the next cell")
	check(absf(m.relative_to(a).x - 2000.0) < 0.001, "moved_by is exact")
	var l := a.lerp_to(b, 0.5)
	check(absf(l.relative_to(a).x - 0.25) < 0.001, "lerp_to is exact")
	var r := WorldPosition.from_bytes(a.to_bytes())
	check(r != null and r.is_equal(a), "bytes round trip")
	check(a.to_bytes().size() == 29 and a.to_bytes()[0] == 1, "byte format: 29 bytes, version 1")
	check(not a.is_equal(b) and a.is_equal_approx(b, 0.6), "equality")
	var c := WorldPosition.create(Vector3i(1, 0, 0), Vector3(600, 0, 0))
	check(c.cell.x == 2 and absf(c.offset.x + 424.0) < 0.001, "an offset outside the cell is folded in")

func _make_world() -> Node3D:
	var world := Node3D.new()
	world.name = "World"
	var origin := FloatingOrigin.new()
	origin.name = "Origin"
	world.add_child(origin)
	var player := Node3D.new()
	player.name = "Player"
	var cam := Camera3D.new()
	cam.doppler_tracking = Camera3D.DOPPLER_TRACKING_PHYSICS_STEP
	cam.current = true
	player.add_child(cam)
	world.add_child(player)
	origin.target = NodePath("../Player")
	root.add_child(world)
	return world

func _test_origin() -> void:
	var world := _make_world()
	var origin: FloatingOrigin = world.get_node("Origin")
	var player: Node3D = world.get_node("Player")
	origin.origin_shifted.connect(_on_shifted)

	var stay := Node3D.new()
	stay.add_to_group("floating_origin_ignore")
	stay.position = Vector3(3000, 0, 0)
	world.add_child(stay)

	var listener := Listener.new()
	listener.add_to_group("floating_origin_listener")
	listener.add_to_group("floating_origin_ignore")
	world.add_child(listener)

	var ball := RigidBody3D.new()
	var bs := CollisionShape3D.new()
	bs.shape = SphereShape3D.new()
	ball.add_child(bs)
	ball.gravity_scale = 0.0
	ball.position = Vector3(2900, 5, -1900)
	world.add_child(ball)
	ball.linear_velocity = Vector3(1, 0, 0)

	var area := Area3D.new()
	var asb := CollisionShape3D.new()
	var abox := BoxShape3D.new()
	abox.size = Vector3(10, 10, 10)
	asb.shape = abox
	area.add_child(asb)
	area.position = ball.position
	world.add_child(area)
	var area_events := [0]
	area.body_exited.connect(func(_b): area_events[0] += 1)
	area.body_entered.connect(func(_b): area_events[0] += 1)

	await physics_frame
	await physics_frame
	area_events[0] = 0

	player.position = Vector3(3000, 5, -2000)
	await physics_frame
	await physics_frame
	await physics_frame
	check(shifts.size() == 1, "one shift happened (got %d)" % shifts.size())
	check(origin.origin_cell == Vector3i(3, 0, -2), "origin cell is (3, 0, -2), got %s" % str(origin.origin_cell))
	check(listener.got.size() == 1 and listener.got[0].is_equal_approx(shifts[0][0]), "a floating_origin_listener (also in the ignore group) gets the shift of the signal: %s" % str(listener.got))
	check(player.global_position.is_equal_approx(Vector3(3000 - 3072, 5, -2000 + 2048)), "player was brought near zero: %s" % str(player.global_position))
	check(stay.global_position == Vector3(3000, 0, 0), "a node in the ignore group did not move")
	var abs_pos := origin.to_world_position(player.global_position).to_doubles()
	check(is_equal_approx(abs_pos[0], 3000.0) and is_equal_approx(abs_pos[1], 5.0) and is_equal_approx(abs_pos[2], -2000.0), "absolute position unchanged: %s" % str(abs_pos))
	check(ball.global_position.x < 0.0 and absf(ball.global_position.x - (2900 - 3072)) < 0.2, "rigid body moved with the world: %s" % str(ball.global_position))
	check(absf(ball.linear_velocity.x - 1.0) < 0.05, "rigid body kept its speed (%f)" % ball.linear_velocity.x)
	check(area_events[0] == 0, "no body entered or left the area because of the shift (%d events)" % area_events[0])
	check(shifts[0][0].is_equal_approx(Vector3(-3072, 0, 2048)), "signal carries the shift: %s" % str(shifts[0][0]))
	check(origin.to_local(origin.to_world_position(Vector3(10, 2, 3))).is_equal_approx(Vector3(10, 2, 3)), "to_local inverts to_world_position")

	# Not shifting vertically keeps the ground at y = 0.
	origin.shift_vertical = false
	player.position = Vector3(0, 5000, 0)
	await physics_frame
	await physics_frame
	check(origin.origin_cell.y == 0 and player.global_position.y == 5000.0, "shift_vertical = false keeps the height")
	origin.shift_vertical = true
	await physics_frame
	await physics_frame
	check(origin.origin_cell.y == 5 and absf(player.global_position.y - (5000.0 - 5120.0)) < 0.01, "vertical shift when allowed: %s" % str(player.global_position))
	world.queue_free()
	await process_frame
	shifts.clear()

func _test_long_flight() -> void:
	var world := _make_world()
	var origin: FloatingOrigin = world.get_node("Origin")
	var player: Node3D = world.get_node("Player")
	var speed := 3000.0
	var dt := 1.0 / Engine.physics_ticks_per_second
	var travelled := 0.0
	var max_local := 0.0
	var n_shifts := [0]
	origin.origin_shifted.connect(func(_s, _c): n_shifts[0] += 1)
	var frames := int(100000.0 / speed / dt) # 100 km
	for i in frames:
		player.global_position += Vector3(speed * dt, 0, 0)
		travelled += speed * dt
		await physics_frame
		max_local = maxf(max_local, absf(player.global_position.x))
	var abs_x := origin.to_world_position(player.global_position).to_doubles()[0]
	print("      flew %.1f km, %d shifts, largest local x %.1f, absolute x %.3f" % [travelled / 1000.0, n_shifts[0], max_local, abs_x])
	check(max_local < 1100.0, "the player never got further than the threshold from zero (%f)" % max_local)
	check(absf(abs_x - travelled) < 0.5, "absolute position after 100 km is right to within 0.5 m (error %f m)" % absf(abs_x - travelled))
	world.queue_free()
