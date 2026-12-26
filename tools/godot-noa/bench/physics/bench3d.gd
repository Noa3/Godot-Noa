extends SceneTree

# 3D physics scenarios. Choose one with `-- scenario=<name>`; `all` runs every scenario in turn.
#   godot --headless --fixed-fps 60 --path . -s bench3d.gd -- scenario=stack
# Nothing is drawn. Every scenario prints one `RESULT` line (see harness.gd).

const Harness := preload("res://harness.gd")

var _world: Node3D


func _init() -> void:
	_start.call_deferred()


func _start() -> void:
	var name := "all"
	for a in OS.get_cmdline_user_args():
		if a.begins_with("scenario="):
			name = a.substr(9)
	var list: Array = ["stack", "heavy", "pyramid", "pile", "tunnel", "chain", "ghost", "roll", "many", "bigpile", "query", "vehicle", "determinism"] if name == "all" else [name]
	for s in list:
		_world = Node3D.new()
		root.add_child(_world)
		await call(s)
		_world.queue_free()
		await physics_frame
		await physics_frame
	quit()


func _floor(size := Vector3(200, 1, 200)) -> StaticBody3D:
	var b := StaticBody3D.new()
	var cs := CollisionShape3D.new()
	var s := BoxShape3D.new()
	s.size = size
	cs.shape = s
	b.add_child(cs)
	b.position = Vector3(0, -size.y * 0.5, 0)
	_world.add_child(b)
	return b


func _box(pos: Vector3, size := Vector3.ONE, mass := 1.0) -> RigidBody3D:
	var b := RigidBody3D.new()
	var cs := CollisionShape3D.new()
	var s := BoxShape3D.new()
	s.size = size
	cs.shape = s
	b.add_child(cs)
	b.mass = mass
	b.position = pos
	_world.add_child(b)
	return b


func _sphere(pos: Vector3, radius := 0.5, mass := 1.0) -> RigidBody3D:
	var b := RigidBody3D.new()
	var cs := CollisionShape3D.new()
	var s := SphereShape3D.new()
	s.radius = radius
	cs.shape = s
	b.add_child(cs)
	b.mass = mass
	b.position = pos
	_world.add_child(b)
	return b


func _sleeping(bodies: Array) -> int:
	var n := 0
	for b in bodies:
		if (b as RigidBody3D).sleeping:
			n += 1
	return n


# A tower of 10 boxes of 1 m, touching with a gap of 1 mm. Measures sideways drift, height lost and sleeping.
func stack() -> void:
	_floor()
	var boxes: Array = []
	for i in 10:
		boxes.append(_box(Vector3(0, 0.5 + i * 1.001, 0)))
	await Harness.run_ticks(self, 5)
	var times := await Harness.run_ticks(self, 600)
	var drift := 0.0
	var lost := 0.0
	for i in boxes.size():
		var b: RigidBody3D = boxes[i]
		drift = maxf(drift, Vector2(b.position.x, b.position.z).length())
		lost = maxf(lost, absf(b.position.y - (0.5 + i * 1.0)))
	Harness.result("stack", {"drift_m": drift, "sink_m": lost, "asleep": "%d/10" % _sleeping(boxes), "ms_tick": Harness.average(times)})


# 1 kg boxes under a heavy box under a 1 kg box (mass ratios 10 and 100): how far the light boxes are squeezed and whether the tower stays.
func heavy() -> void:
	var out := {}
	for ratio in [10.0, 100.0]:
		var holder := Node3D.new()
		_world.add_child(holder)
		var old := _world
		_world = holder
		_floor()
		var boxes: Array = []
		boxes.append(_box(Vector3(0, 0.5, 0), Vector3.ONE, 1.0))
		boxes.append(_box(Vector3(0, 1.501, 0), Vector3.ONE, 1.0))
		boxes.append(_box(Vector3(0, 2.502, 0), Vector3.ONE, ratio))
		boxes.append(_box(Vector3(0, 3.503, 0), Vector3.ONE, 1.0))
		await Harness.run_ticks(self, 600)
		var sink := 0.0
		for i in boxes.size():
			sink = maxf(sink, absf(boxes[i].position.y - (0.5 + i)))
		out["ratio%d_sink_m" % ratio] = snappedf(sink, 0.0001)
		out["ratio%d_drift_m" % ratio] = snappedf(Vector2(boxes[3].position.x, boxes[3].position.z).length(), 0.0001)
		_world = old
		holder.queue_free()
		await physics_frame
		await physics_frame
	Harness.result("heavy", out)


# A pyramid of 12 rows (78 boxes). Perfect stacking should stay put.
func pyramid() -> void:
	_floor()
	var boxes: Array = []
	var rows := 12
	for r in rows:
		var n := rows - r
		for i in n:
			boxes.append(_box(Vector3((i - (n - 1) * 0.5) * 1.002, 0.5 + r * 1.001, 0)))
	await Harness.run_ticks(self, 5)
	var times := await Harness.run_ticks(self, 600)
	var top: RigidBody3D = boxes[boxes.size() - 1]
	Harness.result("pyramid", {"boxes": boxes.size(), "top_y": top.position.y, "top_y_expected": 0.5 + (rows - 1), "asleep": "%d/%d" % [_sleeping(boxes), boxes.size()], "ms_tick": Harness.average(times)})


# Many boxes and balls dropped into an open container. Time of one tick when they are all in contact.
func pile() -> void:
	_floor()
	var walls := [[Vector3(0, 5, 12), Vector3(24, 10, 1)], [Vector3(0, 5, -12), Vector3(24, 10, 1)], [Vector3(12, 5, 0), Vector3(1, 10, 24)], [Vector3(-12, 5, 0), Vector3(1, 10, 24)]]
	for w in walls:
		var wb := StaticBody3D.new()
		var cs := CollisionShape3D.new()
		var s := BoxShape3D.new()
		s.size = w[1]
		cs.shape = s
		wb.add_child(cs)
		wb.position = w[0]
		_world.add_child(wb)
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var bodies: Array = []
	for i in 1000:
		var p := Vector3(rng.randf_range(-10, 10), 1.0 + i * 0.05, rng.randf_range(-10, 10))
		if i % 2 == 0:
			var b := _box(p, Vector3(0.6, 0.6, 0.6), 1.0)
			b.rotation = Vector3(rng.randf() * 3, rng.randf() * 3, rng.randf() * 3)
			bodies.append(b)
		else:
			bodies.append(_sphere(p, 0.3, 1.0))
	await Harness.run_ticks(self, 240)
	var times := await Harness.run_ticks(self, 240)
	var out := 0
	for b in bodies:
		if b.position.y < -1.0 or absf(b.position.x) > 13 or absf(b.position.z) > 13:
			out += 1
	Harness.result("pile", {"bodies": bodies.size(), "ms_tick_avg": Harness.average(times), "ms_tick_p95": Harness.percentile(times, 0.95), "ms_tick_max": Harness.percentile(times, 1.0), "left_container": out, "asleep": "%d/%d" % [_sleeping(bodies), bodies.size()]})


# A small ball against a thin wall at different speeds, with continuous collision detection off and on.
func tunnel() -> void:
	var wall := StaticBody3D.new()
	var cs := CollisionShape3D.new()
	var s := BoxShape3D.new()
	s.size = Vector3(0.05, 20, 20)
	cs.shape = s
	wall.add_child(cs)
	_world.add_child(wall)
	var out := {}
	for ccd in [false, true]:
		for speed in [30, 100, 300]:
			var passed := 0
			var tries := 10
			for k in tries:
				var b := _sphere(Vector3(-3.0 - k * 0.731, k * 0.3 - 1.5, 0), 0.1, 1.0)
				b.gravity_scale = 0.0
				b.continuous_cd = ccd
				b.linear_velocity = Vector3(speed, 0, 0)
				await Harness.run_ticks(self, 60)
				if b.position.x > 0.0:
					passed += 1
				b.queue_free()
			out["%s_%dms" % ["ccd" if ccd else "plain", speed]] = "%d/%d_through" % [passed, tries]
	Harness.result("tunnel", out)


# 30 capsule links on pin joints hang from a fixed point and swing down from horizontal. The largest gap between two joint ends is the stretch.
func chain() -> void:
	var anchor := StaticBody3D.new()
	anchor.position = Vector3(0, 40, 0)
	_world.add_child(anchor)
	var links: Array = []
	var prev: PhysicsBody3D = anchor
	var link_len := 0.5
	var count := 30
	for i in count:
		var b := RigidBody3D.new()
		var cs := CollisionShape3D.new()
		var s := CapsuleShape3D.new()
		s.radius = 0.08
		s.height = link_len
		cs.shape = s
		cs.rotation = Vector3(0, 0, PI / 2)
		b.add_child(cs)
		b.mass = 1.0 if i < count - 1 else 20.0
		b.position = Vector3(link_len * (i + 0.5), 40, 0)
		_world.add_child(b)
		var j := PinJoint3D.new()
		j.position = Vector3(link_len * i, 40, 0)
		_world.add_child(j)
		j.node_a = j.get_path_to(prev)
		j.node_b = j.get_path_to(b)
		links.append(b)
		prev = b
	var st := {"worst": 0.0, "sum": 0.0, "n": 0}
	var cb := func(_i: int) -> void:
		for i in range(1, links.size()):
			var a: RigidBody3D = links[i - 1]
			var b: RigidBody3D = links[i]
			var ea: Vector3 = a.global_transform * Vector3(link_len * 0.5, 0, 0)
			var eb: Vector3 = b.global_transform * Vector3(-link_len * 0.5, 0, 0)
			var gap := ea.distance_to(eb)
			st.worst = maxf(st.worst, gap)
			st.sum += gap
			st.n += 1
	var times := await Harness.run_ticks(self, 600, cb)
	var last: RigidBody3D = links[links.size() - 1]
	var speed_end := last.linear_velocity.length()
	Harness.result("chain", {"links": count, "max_gap_m": st.worst, "mean_gap_m": st.sum / maxi(st.n, 1), "end_speed": speed_end, "ms_tick": Harness.average(times)})


# A character walks at 5 m/s over a floor made of 200 boxes next to each other, then over a floor of one box. A snag shows as a drop of speed or a hop at a seam.
func ghost() -> void:
	for mode in ["seams", "single"]:
		var f := StaticBody3D.new()
		_world.add_child(f)
		if mode == "seams":
			for i in 200:
				var cs := CollisionShape3D.new()
				var s := BoxShape3D.new()
				s.size = Vector3(1, 1, 4)
				cs.shape = s
				cs.position = Vector3(i + 0.5, -0.5, 0)
				f.add_child(cs)
		else:
			var cs := CollisionShape3D.new()
			var s := BoxShape3D.new()
			s.size = Vector3(200, 1, 4)
			cs.shape = s
			cs.position = Vector3(100, -0.5, 0)
			f.add_child(cs)
		var c := CharacterBody3D.new()
		var cc := CollisionShape3D.new()
		var cap := CapsuleShape3D.new()
		cap.radius = 0.4
		cap.height = 1.8
		cc.shape = cap
		c.add_child(cc)
		c.position = Vector3(0.5, 0.95, 0)
		_world.add_child(c)
		var st := {"slow": 0, "hop": 0.0, "min_speed": 99.0}
		var cb := func(i: int) -> void:
			c.velocity.x = 5.0
			c.velocity.y -= 9.8 / 60.0
			c.move_and_slide()
			if i > 10 and c.position.x < 190:
				var v := c.velocity.x
				st.min_speed = minf(st.min_speed, v)
				if v < 4.5:
					st.slow += 1
				st.hop = maxf(st.hop, absf(c.position.y - 0.9))
		await Harness.run_ticks(self, 2200, cb)
		Harness.result("ghost_" + mode, {"min_speed": st.min_speed, "slow_ticks": st.slow, "max_hop_m": st.hop, "end_x": c.position.x})
		c.queue_free()
		f.queue_free()
		await physics_frame


# A ball (0.5 m) rolls at 8 m/s over 100 boxes next to each other, and over one box. Seams can make it hop (ghost collisions).
func roll() -> void:
	var out := {}
	for mode in ["seams", "single"]:
		var f := StaticBody3D.new()
		_world.add_child(f)
		var count := 100
		if mode == "seams":
			for i in count:
				var cs := CollisionShape3D.new()
				var s := BoxShape3D.new()
				s.size = Vector3(2, 1, 4)
				cs.shape = s
				cs.position = Vector3(i * 2.0 + 1.0, -0.5, 0)
				f.add_child(cs)
		else:
			var cs := CollisionShape3D.new()
			var s := BoxShape3D.new()
			s.size = Vector3(count * 2.0, 1, 4)
			cs.shape = s
			cs.position = Vector3(count, -0.5, 0)
			f.add_child(cs)
		var b := _sphere(Vector3(1, 0.55, 0), 0.5, 1.0)
		await Harness.run_ticks(self, 30)
		b.linear_damp = 0.0
		b.linear_velocity = Vector3(8, 0, 0)
		b.angular_velocity = Vector3(0, 0, -16)
		var st := {"hop": 0.0}
		var cb := func(_i: int) -> void:
			if b.position.x < count * 2.0 - 5:
				st.hop = maxf(st.hop, absf(b.position.y - 0.5))
		await Harness.run_ticks(self, 1400, cb)
		out[mode + "_max_hop_m"] = snappedf(st.hop, 0.0001)
		b.queue_free()
		f.queue_free()
		await physics_frame
	Harness.result("roll", out)


# Many bodies at once: 12000 spheres spread out on a grid, resting on a floor. Shows limits (body count) and the cost of a big, mostly sleeping world.
func many() -> void:
	_floor(Vector3(1000, 1, 1000))
	var bodies: Array = []
	for i in 12000:
		bodies.append(_sphere(Vector3((i % 110 - 55) * 3.0, 0.52, (i / 110 - 55) * 3.0), 0.5, 1.0))
	var times := await Harness.run_ticks(self, 60)
	var awake_early := bodies.size() - _sleeping(bodies)
	var times2 := await Harness.run_ticks(self, 180)
	var missing := 0
	for b in bodies:
		if b.position.y > 5.0 or b.position.y < -1.0:
			missing += 1
	Harness.result("many", {"bodies": bodies.size(), "missing_or_fallen": missing, "ms_tick_first_second": Harness.average(times), "ms_tick_after_sleep": Harness.average(times2, 60), "awake_after_1s": awake_early, "asleep_end": _sleeping(bodies)})


# 6000 small boxes dropped into a container 30 m wide: many contacts at once. Bodies that pass through the floor or the walls are counted.
func bigpile() -> void:
	_floor()
	for w in [[Vector3(0, 10, 15.5), Vector3(32, 20, 1)], [Vector3(0, 10, -15.5), Vector3(32, 20, 1)], [Vector3(15.5, 10, 0), Vector3(1, 20, 32)], [Vector3(-15.5, 10, 0), Vector3(1, 20, 32)]]:
		var wb := StaticBody3D.new()
		var cs := CollisionShape3D.new()
		var s := BoxShape3D.new()
		s.size = w[1]
		cs.shape = s
		wb.add_child(cs)
		wb.position = w[0]
		_world.add_child(wb)
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	var bodies: Array = []
	for i in 6000:
		var b := _box(Vector3(rng.randf_range(-14, 14), 0.5 + i * 0.012, rng.randf_range(-14, 14)), Vector3(0.5, 0.5, 0.5), 1.0)
		b.rotation = Vector3(rng.randf() * 3, rng.randf() * 3, rng.randf() * 3)
		bodies.append(b)
	await Harness.run_ticks(self, 300)
	var times := await Harness.run_ticks(self, 120)
	var lost := 0
	for b in bodies:
		if b.position.y < -0.3 or absf(b.position.x) > 15.5 or absf(b.position.z) > 15.5:
			lost += 1
	Harness.result("bigpile", {"bodies": bodies.size(), "lost": lost, "ms_tick_avg": Harness.average(times), "ms_tick_max": Harness.percentile(times, 1.0), "asleep": _sleeping(bodies)})


# Rays, shape casts and overlaps against 2000 static boxes.
func query() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 3
	var f := StaticBody3D.new()
	_world.add_child(f)
	for i in 2000:
		var cs := CollisionShape3D.new()
		var s := BoxShape3D.new()
		s.size = Vector3(rng.randf_range(0.5, 3), rng.randf_range(0.5, 3), rng.randf_range(0.5, 3))
		cs.shape = s
		cs.position = Vector3(rng.randf_range(-50, 50), rng.randf_range(0, 10), rng.randf_range(-50, 50))
		f.add_child(cs)
	await Harness.run_ticks(self, 5)
	var space := _world.get_world_3d().direct_space_state
	var t0 := Time.get_ticks_usec()
	var hits := 0
	var q := PhysicsRayQueryParameters3D.new()
	for i in 20000:
		q.from = Vector3(rng.randf_range(-50, 50), 20, rng.randf_range(-50, 50))
		q.to = q.from + Vector3(rng.randf_range(-10, 10), -30, rng.randf_range(-10, 10))
		if not space.intersect_ray(q).is_empty():
			hits += 1
	var ray_us := (Time.get_ticks_usec() - t0) / 20000.0
	var sp := SphereShape3D.new()
	sp.radius = 0.5
	var sq := PhysicsShapeQueryParameters3D.new()
	sq.shape = sp
	t0 = Time.get_ticks_usec()
	var cast_hits := 0
	for i in 5000:
		sq.transform = Transform3D(Basis(), Vector3(rng.randf_range(-50, 50), 15, rng.randf_range(-50, 50)))
		sq.motion = Vector3(0, -20, 0)
		var r := space.cast_motion(sq)
		if r[0] < 1.0:
			cast_hits += 1
	var cast_us := (Time.get_ticks_usec() - t0) / 5000.0
	t0 = Time.get_ticks_usec()
	var overlaps := 0
	sp.radius = 3.0
	for i in 5000:
		sq.transform = Transform3D(Basis(), Vector3(rng.randf_range(-50, 50), rng.randf_range(0, 10), rng.randf_range(-50, 50)))
		sq.motion = Vector3.ZERO
		overlaps += space.intersect_shape(sq, 32).size()
	var over_us := (Time.get_ticks_usec() - t0) / 5000.0
	Harness.result("query", {"ray_us": ray_us, "ray_hits": hits, "shapecast_us": cast_us, "shapecast_hits": cast_hits, "overlap_us": over_us, "overlaps": overlaps})


# A car with VehicleBody3D: drives straight, then turns at speed.
func vehicle() -> void:
	_floor(Vector3(1000, 1, 1000))
	var car := VehicleBody3D.new()
	car.mass = 1200.0
	var cs := CollisionShape3D.new()
	var s := BoxShape3D.new()
	s.size = Vector3(1.8, 0.6, 4.0)
	cs.shape = s
	car.add_child(cs)
	car.position = Vector3(0, 1.0, 0)
	_world.add_child(car)
	for p in [Vector3(-0.9, -0.2, -1.4), Vector3(0.9, -0.2, -1.4), Vector3(-0.9, -0.2, 1.4), Vector3(0.9, -0.2, 1.4)]:
		var w := VehicleWheel3D.new()
		w.position = p
		w.use_as_traction = p.z < 0
		w.use_as_steering = p.z < 0
		w.wheel_radius = 0.35
		w.wheel_rest_length = 0.25
		w.suspension_travel = 0.3
		w.suspension_stiffness = 40.0
		w.wheel_friction_slip = 3.0
		car.add_child(w)
	await Harness.run_ticks(self, 120)
	var st := {"drift": 0.0, "roll": 0.0}
	car.engine_force = 6000.0
	var cb := func(_i: int) -> void:
		st.drift = maxf(st.drift, absf(car.position.x))
	await Harness.run_ticks(self, 600, cb)
	var speed_straight := (-car.global_transform.basis.z).dot(car.linear_velocity)
	var drift_straight: float = st.drift
	car.steering = 0.25
	var flipped := false
	var cb2 := func(_i: int) -> void:
		var up := car.global_transform.basis.y
		st.roll = maxf(st.roll, rad_to_deg(acos(clampf(up.y, -1, 1))))
	await Harness.run_ticks(self, 400, cb2)
	flipped = car.global_transform.basis.y.y < 0.3
	Harness.result("vehicle", {"speed_ms": absf(speed_straight), "drift_m": drift_straight, "turn_speed_ms": car.linear_velocity.length(), "max_tilt_deg": st.roll, "flipped": flipped})


# One busy scene. Run.py starts this twice and compares the hashes of the end positions.
func determinism() -> void:
	_floor()
	var rng := RandomNumberGenerator.new()
	rng.seed = 11
	var bodies: Array = []
	for i in 150:
		var p := Vector3(rng.randf_range(-3, 3), 1.0 + i * 0.4, rng.randf_range(-3, 3))
		bodies.append(_box(p, Vector3(0.7, 0.5, 0.9)) if i % 2 == 0 else _sphere(p, 0.35))
	await Harness.run_ticks(self, 300)
	var h := 0
	for b in bodies:
		h = hash([h, b.position, b.rotation])
	Harness.result("determinism", {"hash": h})
