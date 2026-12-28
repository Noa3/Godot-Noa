extends SceneTree

# 2D physics scenarios (Godot Physics 2D). Choose one with `-- scenario=<name>`; `all` runs every scenario in turn.
#   godot --headless --fixed-fps 60 --path . -s bench2d.gd -- scenario=stack
# Nothing is drawn. Every scenario prints one `RESULT` line (see harness.gd). Y points down; gravity is set from the project.

const Harness := preload("res://harness.gd")

var _world: Node2D
var _end_mass := 20.0
var _count := 1000 # Bodies in the pile scenario (count=N).


func _init() -> void:
	_start.call_deferred()


func _start() -> void:
	var name := "all"
	for a in OS.get_cmdline_user_args():
		if a.begins_with("scenario="):
			name = a.substr(9)
		elif a.begins_with("endmass="):
			_end_mass = float(a.substr(8))
		elif a.begins_with("count="):
			_count = int(a.substr(6))
	var list: Array = ["stack", "heavy", "pyramid", "pile", "tunnel", "chain", "hang", "ghost", "roll", "query", "determinism"] if name == "all" else [name]
	for s in list:
		_world = Node2D.new()
		root.add_child(_world)
		await call(s)
		_world.queue_free()
		await physics_frame
		await physics_frame
	quit()


func _rect_shape(size: Vector2) -> RectangleShape2D:
	var s := RectangleShape2D.new()
	s.size = size
	return s


func _floor(width := 4000.0) -> StaticBody2D:
	var b := StaticBody2D.new()
	var cs := CollisionShape2D.new()
	cs.shape = _rect_shape(Vector2(width, 200))
	b.add_child(cs)
	b.position = Vector2(0, 100)
	_world.add_child(b)
	return b


# Sizes are in pixels (1 m = 100 px). Positions are the centre of the body.
func _box(pos: Vector2, size := Vector2(100, 100), mass := 1.0) -> RigidBody2D:
	var b := RigidBody2D.new()
	var cs := CollisionShape2D.new()
	cs.shape = _rect_shape(size)
	b.add_child(cs)
	b.mass = mass
	b.position = pos
	_world.add_child(b)
	return b


func _circle(pos: Vector2, radius := 50.0, mass := 1.0) -> RigidBody2D:
	var b := RigidBody2D.new()
	var cs := CollisionShape2D.new()
	var s := CircleShape2D.new()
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
		if (b as RigidBody2D).sleeping:
			n += 1
	return n


# A tower of 10 boxes of 100 px, touching with a gap of 0.1 px. Distances are printed in px.
func stack() -> void:
	_floor()
	var boxes: Array = []
	for i in 10:
		boxes.append(_box(Vector2(0, -50 - i * 100.1)))
	await Harness.run_ticks(self, 5)
	var times := await Harness.run_ticks(self, 600)
	var drift := 0.0
	var lost := 0.0
	for i in boxes.size():
		var b: RigidBody2D = boxes[i]
		drift = maxf(drift, absf(b.position.x))
		lost = maxf(lost, absf(b.position.y - (-50.0 - i * 100.0)))
	Harness.result("stack", {"drift_px": drift, "sink_px": lost, "asleep": "%d/10" % _sleeping(boxes), "ms_tick": Harness.average(times)})


func heavy() -> void:
	var out := {}
	for ratio in [10.0, 100.0]:
		var holder := Node2D.new()
		_world.add_child(holder)
		var old := _world
		_world = holder
		_floor()
		var boxes: Array = []
		var masses := [1.0, 1.0, ratio, 1.0]
		for i in 4:
			boxes.append(_box(Vector2(0, -50 - i * 100.1), Vector2(100, 100), masses[i]))
		await Harness.run_ticks(self, 600)
		var sink := 0.0
		for i in boxes.size():
			sink = maxf(sink, absf(boxes[i].position.y - (-50.0 - i * 100.0)))
		out["ratio%d_sink_px" % ratio] = snappedf(sink, 0.01)
		out["ratio%d_drift_px" % ratio] = snappedf(absf(boxes[3].position.x), 0.01)
		_world = old
		holder.queue_free()
		await physics_frame
		await physics_frame
	Harness.result("heavy", out)


func pyramid() -> void:
	_floor()
	var boxes: Array = []
	var rows := 12
	for r in rows:
		var n := rows - r
		for i in n:
			boxes.append(_box(Vector2((i - (n - 1) * 0.5) * 100.2, -50 - r * 100.1)))
	await Harness.run_ticks(self, 5)
	var times := await Harness.run_ticks(self, 600)
	var top: RigidBody2D = boxes[boxes.size() - 1]
	Harness.result("pyramid", {"boxes": boxes.size(), "top_y_px": top.position.y, "top_y_expected_px": -50.0 - (rows - 1) * 100.0, "asleep": "%d/%d" % [_sleeping(boxes), boxes.size()], "ms_tick": Harness.average(times)})


func pile() -> void:
	_floor()
	for w in [[Vector2(-1300, -2000), Vector2(200, 4000)], [Vector2(1300, -2000), Vector2(200, 4000)]]:
		var wb := StaticBody2D.new()
		var cs := CollisionShape2D.new()
		cs.shape = _rect_shape(w[1])
		wb.add_child(cs)
		wb.position = w[0]
		_world.add_child(wb)
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var bodies: Array = []
	for i in _count:
		var p := Vector2((i % 28 - 13.5) * 70.0 + rng.randf_range(-3, 3), -300 - (i / 28) * 70.0)
		if i % 2 == 0:
			var b := _box(p, Vector2(60, 60))
			b.rotation = rng.randf() * 3
			bodies.append(b)
		else:
			bodies.append(_circle(p, 30.0))
	await Harness.run_ticks(self, 240)
	var times := await Harness.run_ticks(self, 240)
	var out := 0
	for b in bodies:
		if b.position.y > 30.0 or absf(b.position.x) > 1300:
			out += 1
	Harness.result("pile", {"bodies": bodies.size(), "ms_tick_avg": Harness.average(times), "ms_tick_p95": Harness.percentile(times, 0.95), "ms_tick_max": Harness.percentile(times, 1.0), "left_container": out, "asleep": "%d/%d" % [_sleeping(bodies), bodies.size()]})


# Ball (10 px radius) against a 5 px thick wall; speed in px/s. The modes of RigidBody2D.continuous_cd are compared.
func tunnel() -> void:
	var wall := StaticBody2D.new()
	var cs := CollisionShape2D.new()
	cs.shape = _rect_shape(Vector2(5, 2000))
	wall.add_child(cs)
	_world.add_child(wall)
	var out := {}
	var modes := {"off": RigidBody2D.CCD_MODE_DISABLED, "ray": RigidBody2D.CCD_MODE_CAST_RAY, "shape": RigidBody2D.CCD_MODE_CAST_SHAPE}
	for mode in modes:
		for speed in [3000, 10000, 30000]:
			var passed := 0
			var tries := 10
			for k in tries:
				var b := _circle(Vector2(-300.0 - k * 73.1, k * 30.0 - 150.0), 10.0, 1.0)
				b.gravity_scale = 0.0
				b.continuous_cd = modes[mode]
				b.linear_velocity = Vector2(speed, 0)
				await Harness.run_ticks(self, 60)
				if b.position.x > 0.0:
					passed += 1
				b.queue_free()
			out["%s_%dpx" % [mode, speed]] = "%d/%d_through" % [passed, tries]
	Harness.result("tunnel", out)


func chain() -> void:
	var anchor := StaticBody2D.new()
	anchor.position = Vector2(0, -4000)
	_world.add_child(anchor)
	var links: Array = []
	var prev: PhysicsBody2D = anchor
	var link_len := 50.0
	var count := 30
	for i in count:
		var b := RigidBody2D.new()
		var cs := CollisionShape2D.new()
		var s := CapsuleShape2D.new()
		s.radius = 8.0
		s.height = link_len + 16.0
		cs.shape = s
		cs.rotation = PI / 2
		b.add_child(cs)
		b.mass = 1.0 if i < count - 1 else _end_mass
		b.position = Vector2(link_len * (i + 0.5), -4000)
		_world.add_child(b)
		var j := PinJoint2D.new()
		j.position = Vector2(link_len * i, -4000)
		_world.add_child(j)
		j.node_a = j.get_path_to(prev)
		j.node_b = j.get_path_to(b)
		links.append(b)
		prev = b
	var st := {"worst": 0.0, "sum": 0.0, "n": 0}
	var cb := func(_i: int) -> void:
		for i in range(1, links.size()):
			var a: RigidBody2D = links[i - 1]
			var b: RigidBody2D = links[i]
			var ea: Vector2 = a.global_transform * Vector2(link_len * 0.5, 0)
			var eb: Vector2 = b.global_transform * Vector2(-link_len * 0.5, 0)
			var gap := ea.distance_to(eb)
			st.worst = maxf(st.worst, gap)
			st.sum += gap
			st.n += 1
	var times := await Harness.run_ticks(self, 600, cb)
	Harness.result("chain", {"links": count, "max_gap_px": st.worst, "mean_gap_px": st.sum / maxi(st.n, 1), "end_speed": links[links.size() - 1].linear_velocity.length(), "ms_tick": Harness.average(times)})


# The same chain, hanging straight down with a 20 times heavier end: the stretch of the joints from second 5 to 15, which depends less on chance than the swinging chain.
func hang() -> void:
	var anchor := StaticBody2D.new()
	anchor.position = Vector2(0, -4000)
	_world.add_child(anchor)
	var links: Array = []
	var prev: PhysicsBody2D = anchor
	var link_len := 50.0
	var count := 30
	for i in count:
		var b := RigidBody2D.new()
		var cs := CollisionShape2D.new()
		var s := CapsuleShape2D.new()
		s.radius = 8.0
		s.height = link_len + 16.0
		cs.shape = s
		b.add_child(cs)
		b.mass = 1.0 if i < count - 1 else _end_mass
		b.position = Vector2(0, -4000 + link_len * (i + 0.5))
		_world.add_child(b)
		var j := PinJoint2D.new()
		j.position = Vector2(0, -4000 + link_len * i)
		_world.add_child(j)
		j.node_a = j.get_path_to(prev)
		j.node_b = j.get_path_to(b)
		links.append(b)
		prev = b
	var st := {"worst": 0.0, "sum": 0.0, "n": 0}
	var cb := func(i: int) -> void:
		if i < 300:
			return
		for k in range(1, links.size()):
			var a: RigidBody2D = links[k - 1]
			var b: RigidBody2D = links[k]
			var gap: float = (a.global_transform * Vector2(0, link_len * 0.5)).distance_to(b.global_transform * Vector2(0, -link_len * 0.5))
			st.worst = maxf(st.worst, gap)
			st.sum += gap
			st.n += 1
	await Harness.run_ticks(self, 900, cb)
	Harness.result("hang", {"end_mass": _end_mass, "links": count, "max_gap_px": st.worst, "mean_gap_px": st.sum / maxi(st.n, 1), "end_below_start_px": links[links.size() - 1].position.y - (-4000)})


# A character (CharacterBody2D) runs at 500 px/s over 200 tiles of 100 px next to each other, then over one long box.
func ghost() -> void:
	for mode in ["seams", "single"]:
		var f := StaticBody2D.new()
		_world.add_child(f)
		if mode == "seams":
			for i in 200:
				var cs := CollisionShape2D.new()
				cs.shape = _rect_shape(Vector2(100, 100))
				cs.position = Vector2(i * 100.0 + 50, 50)
				f.add_child(cs)
		else:
			var cs := CollisionShape2D.new()
			cs.shape = _rect_shape(Vector2(20000, 100))
			cs.position = Vector2(10000, 50)
			f.add_child(cs)
		var c := CharacterBody2D.new()
		var cc := CollisionShape2D.new()
		var cap := CapsuleShape2D.new()
		cap.radius = 30.0
		cap.height = 120.0
		cc.shape = cap
		c.add_child(cc)
		c.position = Vector2(50, -61)
		_world.add_child(c)
		var st := {"slow": 0, "hop": 0.0, "min_speed": 9999.0}
		var cb := func(i: int) -> void:
			c.velocity.x = 500.0
			c.velocity.y += 980.0 / 60.0
			c.move_and_slide()
			if i > 10 and c.position.x < 19000:
				var v := c.velocity.x
				st.min_speed = minf(st.min_speed, v)
				if v < 450.0:
					st.slow += 1
				st.hop = maxf(st.hop, absf(c.position.y - (-60.0)))
		await Harness.run_ticks(self, 2200, cb)
		Harness.result("ghost_" + mode, {"min_speed": st.min_speed, "slow_ticks": st.slow, "max_hop_px": st.hop, "end_x": c.position.x})
		c.queue_free()
		f.queue_free()
		await physics_frame


# A ball (50 px radius) rolls at 800 px/s over 100 tiles of 200 px next to each other, then over one long box.
func roll() -> void:
	var out := {}
	for mode in ["seams", "single"]:
		var f := StaticBody2D.new()
		_world.add_child(f)
		var count := 100
		if mode == "seams":
			for i in count:
				var cs := CollisionShape2D.new()
				cs.shape = _rect_shape(Vector2(200, 100))
				cs.position = Vector2(i * 200.0 + 100, 50)
				f.add_child(cs)
		else:
			var cs := CollisionShape2D.new()
			cs.shape = _rect_shape(Vector2(count * 200.0, 100))
			cs.position = Vector2(count * 100.0, 50)
			f.add_child(cs)
		var b := _circle(Vector2(100, -51), 50.0, 1.0)
		await Harness.run_ticks(self, 30)
		b.linear_damp = 0.0
		b.linear_velocity = Vector2(800, 0)
		b.angular_velocity = 16.0
		var st := {"hop": 0.0}
		var cb := func(_i: int) -> void:
			if b.position.x < count * 200.0 - 500:
				st.hop = maxf(st.hop, absf(b.position.y - (-50.0)))
		await Harness.run_ticks(self, 1400, cb)
		out[mode + "_max_hop_px"] = snappedf(st.hop, 0.01)
		b.queue_free()
		f.queue_free()
		await physics_frame
	Harness.result("roll", out)


func query() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 3
	var f := StaticBody2D.new()
	_world.add_child(f)
	for i in 2000:
		var cs := CollisionShape2D.new()
		cs.shape = _rect_shape(Vector2(rng.randf_range(50, 300), rng.randf_range(50, 300)))
		cs.position = Vector2(rng.randf_range(-5000, 5000), rng.randf_range(-1000, 1000))
		f.add_child(cs)
	await Harness.run_ticks(self, 5)
	var space := _world.get_world_2d().direct_space_state
	var t0 := Time.get_ticks_usec()
	var hits := 0
	var q := PhysicsRayQueryParameters2D.new()
	for i in 20000:
		q.from = Vector2(rng.randf_range(-5000, 5000), -1500)
		q.to = q.from + Vector2(rng.randf_range(-1000, 1000), 3000)
		if not space.intersect_ray(q).is_empty():
			hits += 1
	var ray_us := (Time.get_ticks_usec() - t0) / 20000.0
	var circle := CircleShape2D.new()
	circle.radius = 50.0
	var sq := PhysicsShapeQueryParameters2D.new()
	sq.shape = circle
	t0 = Time.get_ticks_usec()
	var cast_hits := 0
	for i in 5000:
		sq.transform = Transform2D(0.0, Vector2(rng.randf_range(-5000, 5000), -1500))
		sq.motion = Vector2(0, 3000)
		var r := space.cast_motion(sq)
		if r[0] < 1.0:
			cast_hits += 1
	var cast_us := (Time.get_ticks_usec() - t0) / 5000.0
	circle.radius = 300.0
	t0 = Time.get_ticks_usec()
	var overlaps := 0
	for i in 5000:
		sq.transform = Transform2D(0.0, Vector2(rng.randf_range(-5000, 5000), rng.randf_range(-1000, 1000)))
		sq.motion = Vector2.ZERO
		overlaps += space.intersect_shape(sq, 32).size()
	var over_us := (Time.get_ticks_usec() - t0) / 5000.0
	Harness.result("query", {"ray_us": ray_us, "ray_hits": hits, "shapecast_us": cast_us, "shapecast_hits": cast_hits, "overlap_us": over_us, "overlaps": overlaps})


func determinism() -> void:
	_floor()
	var rng := RandomNumberGenerator.new()
	rng.seed = 11
	var bodies: Array = []
	for i in 150:
		var p := Vector2(rng.randf_range(-300, 300), -100 - i * 40.0)
		bodies.append(_box(p, Vector2(70, 50)) if i % 2 == 0 else _circle(p, 35.0))
	await Harness.run_ticks(self, 300)
	var h := 0
	for b in bodies:
		h = hash([h, b.position, b.rotation])
	Harness.result("determinism", {"hash": h})
