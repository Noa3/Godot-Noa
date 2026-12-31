# Compares StrandSolver (direct and iterative) with the joint chains of the physics engines and with Jolt's soft body.
#   godot --headless --fixed-fps 60 --path tools/godot-noa/tests/strand_solver -s compare.gd -- scenario=chain3d
#   scenarios: chain3d (Jolt or --physics-engine GodotPhysics3D), hang2d (Godot Physics 2D, end=N), cloth (Jolt soft body)
# Every line is `RESULT <scenario> <solver> key=value ...`. Strain = abs(length / rest length - 1) of the worst segment.
extends SceneTree

var _scenario := "chain3d"
var _end_mass := 20.0
var _world: Node


func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("scenario="):
			_scenario = a.substr(9)
		elif a.begins_with("end="):
			_end_mass = float(a.substr(4))
	call_deferred("_start")


func _start() -> void:
	_world = Node.new()
	root.add_child(_world)
	await call(_scenario)
	quit()


func _result(solver: String, values: Dictionary) -> void:
	var parts := PackedStringArray()
	for k in values:
		var v = values[k]
		parts.append("%s=%s" % [k, ("%.4f" % v) if v is float else str(v)])
	print("RESULT ", _scenario, " ", solver, " ", " ".join(parts))


# --- Strand scenes -------------------------------------------------------------------------------------------

func _make_rope(count: int, seg: float, origin: Vector3, dir: Vector3, end_mass: float) -> StrandSolver:
	var s := StrandSolver.new()
	var pts := PackedVector3Array()
	var w := PackedFloat32Array()
	for i in count:
		pts.append(origin + dir * (seg * i))
		w.append(0.0 if i == 0 else (1.0 / end_mass if i == count - 1 else 1.0))
	s.add_strand(pts, w)
	return s


# Runs the strand solver for `ticks` frames and returns {peak, final, us}. Peak strain over the second half.
func _run_strand(s: StrandSolver, ticks: int) -> Dictionary:
	var peak := 0.0
	var total_us := 0.0
	var n := 0
	for i in ticks:
		s.step(1.0 / 60.0)
		if i >= 30:
			total_us += s.get_last_step_time_usec()
			n += 1
		if i >= ticks / 2:
			peak = maxf(peak, s.get_strain()["max"])
	var pos := s.get_positions()
	var bad := false
	for p in pos:
		if not (absf(p.x) < 1e5 and absf(p.y) < 1e5 and absf(p.z) < 1e5):
			bad = true
	return {"peak_pct": peak * 100.0, "final_pct": float(s.get_strain()["max"]) * 100.0, "us_per_tick": total_us / maxi(n, 1), "exploded": bad or peak > 5.0}


func _strand_configs() -> Array:
	return [
		{"label": "iterative sub=8 it=4", "solver": StrandSolver.SOLVER_ITERATIVE, "sub": 8, "it": 4},
		{"label": "iterative sub=8 it=16", "solver": StrandSolver.SOLVER_ITERATIVE, "sub": 8, "it": 16},
		{"label": "iterative sub=16 it=32", "solver": StrandSolver.SOLVER_ITERATIVE, "sub": 16, "it": 32},
		{"label": "direct sub=4", "solver": StrandSolver.SOLVER_DIRECT, "sub": 4, "polish": 0},
		{"label": "direct sub=8", "solver": StrandSolver.SOLVER_DIRECT, "sub": 8, "polish": 0},
		{"label": "direct sub=4 polish=2", "solver": StrandSolver.SOLVER_DIRECT, "sub": 4, "polish": 2},
		{"label": "direct sub=8 polish=2", "solver": StrandSolver.SOLVER_DIRECT, "sub": 8, "polish": 2},
	]


func _apply(s: StrandSolver, c: Dictionary) -> void:
	s.solver = c["solver"]
	s.substeps = c["sub"]
	s.iterations = c.get("it", 1)
	s.polish_sweeps = c.get("polish", 0)


# --- chain3d: the joint chain of bench3d (30 links of 0.5 m, horizontal at release, end x20) ------------------

func chain3d() -> void:
	var link_len := 0.5
	var count := 30
	var anchor := StaticBody3D.new()
	anchor.position = Vector3(0, 40, 0)
	_world.add_child(anchor)
	var links: Array = []
	var prev: PhysicsBody3D = anchor
	for i in count:
		var b := RigidBody3D.new()
		var cs := CollisionShape3D.new()
		var sh := CapsuleShape3D.new()
		sh.radius = 0.08
		sh.height = link_len
		cs.shape = sh
		cs.rotation = Vector3(0, 0, PI / 2)
		b.add_child(cs)
		b.mass = 1.0 if i < count - 1 else _end_mass
		b.position = Vector3(link_len * (i + 0.5), 40, 0)
		_world.add_child(b)
		var j := PinJoint3D.new()
		j.position = Vector3(link_len * i, 40, 0)
		_world.add_child(j)
		j.node_a = j.get_path_to(prev)
		j.node_b = j.get_path_to(b)
		links.append(b)
		prev = b
	var worst := 0.0
	var times := PackedFloat32Array()
	var t0 := Time.get_ticks_usec()
	for t in 600:
		await physics_frame
		var t1 := Time.get_ticks_usec()
		if t >= 60:
			times.append((t1 - t0) / 1000.0)
		t0 = t1
		if t >= 300:
			for i in range(1, links.size()):
				var ea: Vector3 = links[i - 1].global_transform * Vector3(link_len * 0.5, 0, 0)
				var eb: Vector3 = links[i].global_transform * Vector3(-link_len * 0.5, 0, 0)
				worst = maxf(worst, ea.distance_to(eb))
	var avg := 0.0
	for x in times:
		avg += x
	_result("joints:" + ProjectSettings.get_setting("physics/3d/physics_engine"), {"peak_pct": worst / link_len * 100.0, "ms_per_tick_all_bodies": avg / maxi(times.size(), 1), "note": "gap between link ends"})
	for c in _strand_configs():
		var s := _make_rope(count + 1, link_len, Vector3(0, 40, 0), Vector3(1, 0, 0), _end_mass)
		_apply(s, c)
		var r := _run_strand(s, 600)
		_result("strand:" + c["label"], r)


# --- hang2d: the 2D hang scene (30 links of 50 px hanging from the top) -------------------------------------

func hang2d() -> void:
	var link_len := 50.0
	var count := 30
	var anchor := StaticBody2D.new()
	anchor.position = Vector2(0, -4000)
	_world.add_child(anchor)
	var links: Array = []
	var prev: PhysicsBody2D = anchor
	for i in count:
		var b := RigidBody2D.new()
		var cs := CollisionShape2D.new()
		var sh := CapsuleShape2D.new()
		sh.radius = 8.0
		sh.height = link_len + 16.0
		cs.shape = sh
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
	var worst := 0.0
	var times := PackedFloat32Array()
	var t0 := Time.get_ticks_usec()
	for t in 900:
		await physics_frame
		var t1 := Time.get_ticks_usec()
		if t >= 60:
			times.append((t1 - t0) / 1000.0)
		t0 = t1
		if t >= 300:
			for k in range(1, links.size()):
				var gap: float = (links[k - 1].global_transform * Vector2(0, link_len * 0.5)).distance_to(links[k].global_transform * Vector2(0, -link_len * 0.5))
				worst = maxf(worst, gap)
	var avg := 0.0
	for x in times:
		avg += x
	_result("joints:GodotPhysics2D", {"peak_pct": worst / link_len * 100.0, "ms_per_tick_all_bodies": avg / maxi(times.size(), 1), "end_mass": _end_mass})
	for c in _strand_configs():
		var s := _make_rope(count + 1, link_len, Vector3(0, -4000, 0), Vector3(0, 1, 0), _end_mass)
		s.gravity = Vector3(0, 980, 0)
		_apply(s, c)
		var r := _run_strand(s, 900)
		r["end_mass"] = _end_mass
		_result("strand:" + c["label"], r)


# --- cloth: a square sheet hanging from its top edge, Jolt soft body against yarn solving ------------------

func cloth() -> void:
	var n := 24
	var spacing := 0.06
	# Jolt soft body.
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	for y in n - 1:
		for x in n - 1:
			var a := Vector3(x * spacing, -y * spacing, 0)
			var b := Vector3((x + 1) * spacing, -y * spacing, 0)
			var c := Vector3(x * spacing, -(y + 1) * spacing, 0)
			var d := Vector3((x + 1) * spacing, -(y + 1) * spacing, 0)
			for p in [a, b, c, b, d, c]:
				st.add_vertex(p)
	st.index()
	var mesh := st.commit()
	var sb := SoftBody3D.new()
	sb.mesh = mesh
	sb.total_mass = float(n * n) * 0.05
	sb.simulation_precision = 5
	sb.position = Vector3(0, 30, 0)
	_world.add_child(sb)
	await physics_frame
	# Pin the top row: points at y == 0.
	var rid := sb.get_physics_rid()

	var points := []
	var np := 0
	# Find the number of points by probing until positions repeat the origin (Jolt merges the vertices of the index).
	var arrays := mesh.surface_get_arrays(0)
	np = (arrays[Mesh.ARRAY_VERTEX] as PackedVector3Array).size()
	for i in np:
		var v: Vector3 = arrays[Mesh.ARRAY_VERTEX][i]
		if is_zero_approx(v.y):
			sb.set_point_pinned(i, true)
		points.append(v)
	var edges := []
	var idx: PackedInt32Array = arrays[Mesh.ARRAY_INDEX]
	var seen := {}
	for t in idx.size() / 3:
		for k in 3:
			var a: int = idx[t * 3 + k]
			var b: int = idx[t * 3 + (k + 1) % 3]
			var key := Vector2i(mini(a, b), maxi(a, b))
			if not seen.has(key):
				seen[key] = true
				edges.append([a, b, (points[a] as Vector3).distance_to(points[b])])
	var worst := 0.0
	var times := PackedFloat32Array()
	var t0 := Time.get_ticks_usec()
	for t in 360:
		await physics_frame
		var t1 := Time.get_ticks_usec()
		if t >= 60:
			times.append((t1 - t0) / 1000.0)
		t0 = t1
		if t >= 240:
			for e in edges:
				var pa := PhysicsServer3D.soft_body_get_point_global_position(rid, e[0])
				var pb := PhysicsServer3D.soft_body_get_point_global_position(rid, e[1])
				worst = maxf(worst, absf(pa.distance_to(pb) / e[2] - 1.0))
	var avg := 0.0
	for x in times:
		avg += x
	_result("jolt_soft_body precision=5", {"peak_pct": worst * 100.0, "ms_per_tick_all_bodies": avg / maxi(times.size(), 1), "points": np})
	sb.queue_free()
	# Yarn solver: warp and weft strands.
	for c in [
		{"label": "iterative sub=4 it=4", "solver": StrandSolver.SOLVER_ITERATIVE, "sub": 4, "it": 4},
		{"label": "iterative sub=8 it=8", "solver": StrandSolver.SOLVER_ITERATIVE, "sub": 8, "it": 8},
		{"label": "yarn direct sub=4", "solver": StrandSolver.SOLVER_DIRECT, "sub": 4},
		{"label": "yarn direct sub=8", "solver": StrandSolver.SOLVER_DIRECT, "sub": 8},
	]:
		var s := StrandSolver.new()
		var pts := PackedVector3Array()
		var w := PackedFloat32Array()
		for y in n:
			for x in n:
				pts.append(Vector3(x * spacing, 30 - y * spacing, 0))
				w.append(0.0 if y == 0 else 1.0 / 0.05)
		s.add_grid(pts, w, n, n)
		_apply(s, c)
		var r := _run_strand(s, 360)
		r["points"] = n * n
		_result("strand:" + c["label"], r)
