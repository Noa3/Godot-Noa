# Checks of StrandSolver: godot --headless --fixed-fps 60 --path tools/godot-noa/tests/strand_solver -s check.gd
extends SceneTree

var failures := 0
var checks := 0


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func rope(count: int, seg: float, origin: Vector3, dir: Vector3, end_inv_mass := 1.0) -> StrandSolver:
	var s := StrandSolver.new()
	var pts := PackedVector3Array()
	var w := PackedFloat32Array()
	for i in count:
		pts.append(origin + dir * (seg * i))
		w.append(0.0 if i == 0 else (end_inv_mass if i == count - 1 else 1.0))
	s.add_strand(pts, w)
	return s


func run(s: StrandSolver, frames: int) -> void:
	for i in frames:
		s.step(1.0 / 60.0)


func _initialize() -> void:
	# A hanging rope with a heavy end does not stretch (the iterative solver with the same cost does).
	var s := rope(32, 0.1, Vector3(0, 10, 0), Vector3(0, -1, 0), 1.0 / 100.0)
	s.substeps = 4
	run(s, 240)
	check(s.get_strain()["max"] < 0.001, "direct: hanging rope with a x100 end does not stretch (%f)" % s.get_strain()["max"])
	var end := s.get_position(31)
	check(absf(end.y - (10.0 - 3.1)) < 0.01 and absf(end.x) < 0.01, "direct: the end hangs straight down (%s)" % str(end))
	var it := rope(32, 0.1, Vector3(0, 10, 0), Vector3(0, -1, 0), 1.0 / 100.0)
	it.solver = StrandSolver.SOLVER_ITERATIVE
	it.substeps = 4
	it.iterations = 4
	run(it, 240)
	check(it.get_strain()["max"] > 10.0 * s.get_strain()["max"] + 0.01, "iterative with the same substeps stretches clearly more (%f)" % it.get_strain()["max"])

	# A pinned root that moves drags the strand along; the strand keeps its length.
	var r := rope(16, 0.1, Vector3(100000, 5, 0), Vector3(1, 0, 0))
	r.substeps = 4
	for i in 120:
		r.set_position(0, Vector3(100000.0 + sin(i * 0.05) * 1.0, 5, 0))
		r.step(1.0 / 60.0)
	check(r.get_strain()["max"] < 0.01, "moving root, far from the origin: no stretch (%f)" % r.get_strain()["max"])
	check(absf(r.get_position(15).x - 100000.0) < 3.0, "strand far from the origin keeps its precision")

	# Ground contact and friction: a rope falls on the ground and stays.
	var g := rope(16, 0.1, Vector3(0, 2, 0), Vector3(1, 0, 0))
	g.set_inverse_mass(0, 1.0)
	g.set_obstacles(true, 0.0, PackedVector3Array(), PackedFloat32Array())
	g.thickness = 0.01
	g.friction = 1.0
	g.substeps = 8
	run(g, 300)
	var low := true
	for p in g.get_positions():
		if p.y < -0.0001:
			low = false
	check(low, "no particle below the ground")
	check(g.get_strain()["max"] < 0.02, "rope on the ground keeps its length (%f)" % g.get_strain()["max"])
	var v := g.get_velocities()
	var still := 0.0
	for x in v:
		still = maxf(still, x.length())
	check(still < 0.05, "rope on the ground comes to rest (%f)" % still)

	# Sphere and capsule obstacles push the strand out.
	var h := rope(8, 0.1, Vector3(-0.35, 1.0, 0), Vector3(1, 0, 0))
	h.set_inverse_mass(0, 1.0)
	h.gravity = Vector3(0, -9.81, 0)
	h.set_obstacles(false, 0.0, PackedVector3Array([Vector3(0, 0.5, 0)]), PackedFloat32Array([0.3]))
	h.substeps = 8
	run(h, 120)
	var inside := false
	for p in h.get_positions():
		if p.distance_to(Vector3(0, 0.5, 0)) < 0.29:
			inside = true
	check(not inside, "nothing inside the sphere")
	var cap := rope(8, 0.1, Vector3(-0.35, 1.0, 0), Vector3(1, 0, 0))
	cap.set_inverse_mass(0, 1.0)
	cap.set_capsules(PackedVector3Array([Vector3(0, 0.5, -0.5)]), PackedVector3Array([Vector3(0, 0.5, 0.5)]), PackedFloat32Array([0.3]))
	cap.substeps = 8
	run(cap, 120)
	inside = false
	for p in cap.get_positions():
		var closest := Vector3(0, 0.5, clampf(p.z, -0.5, 0.5))
		if p.distance_to(closest) < 0.29:
			inside = true
	check(not inside, "nothing inside the capsule")

	# Wind blows a hanging strand to the side.
	var wd := rope(16, 0.1, Vector3(0, 5, 0), Vector3(0, -1, 0))
	wd.set_wind(Vector3(5, 0, 0), 2.0)
	wd.substeps = 4
	run(wd, 180)
	check(wd.get_position(15).x > 0.3, "wind moves the strand (%f)" % wd.get_position(15).x)

	# Bending keeps a straight strand straighter than without it.
	var soft := rope(16, 0.1, Vector3(0, 5, 0), Vector3(1, 0, 0))
	soft.set_inverse_mass(1, 0.0)
	var stiff := rope(16, 0.1, Vector3(0, 5, 0), Vector3(1, 0, 0))
	stiff.set_inverse_mass(1, 0.0)
	stiff.bending = true
	stiff.bend_compliance = 1e-7
	soft.substeps = 4
	stiff.substeps = 4
	run(soft, 120)
	run(stiff, 120)
	check(stiff.get_position(15).y > soft.get_position(15).y + 0.5, "bending resists sagging (%f against %f)" % [stiff.get_position(15).y, soft.get_position(15).y])

	# Cloth: a hanging sheet keeps its yarn lengths, and a grid is the same with threads on or off.
	for threaded in [false, true]:
		var cl := StrandSolver.new()
		var pts := PackedVector3Array()
		var w := PackedFloat32Array()
		var n := 16
		for y in n:
			for x in n:
				pts.append(Vector3(x * 0.05, 5 - y * 0.05, 0))
				w.append(0.0 if y == 0 else 1.0)
		cl.add_grid(pts, w, n, n)
		cl.threaded = threaded
		cl.substeps = 4
		run(cl, 180)
		check(cl.get_strain()["max"] < 0.01, "cloth hangs without stretching, threaded=%s (%f)" % [str(threaded), cl.get_strain()["max"]])
		check(cl.get_strand_count() == 2 * n, "a grid has one strand per row and column")
		if threaded:
			var cl2 := StrandSolver.new()
			cl2.add_grid(pts, w, n, n)
			cl2.threaded = false
			cl2.substeps = 4
			run(cl2, 180)
			check(cl.get_positions() == cl2.get_positions(), "threaded and single-threaded results are the same")

	# Many strands: same result threaded or not, and independent of each other.
	var many := [StrandSolver.new(), StrandSolver.new()]
	for k in 2:
		for i in 200:
			var pts := PackedVector3Array()
			var w := PackedFloat32Array()
			for j in 12:
				pts.append(Vector3(i * 0.2, 3 - j * 0.1, 0))
				w.append(0.0 if j == 0 else 1.0)
			many[k].add_strand(pts, w)
		many[k].threaded = k == 1
		many[k].substeps = 4
		run(many[k], 60)
	check(many[0].get_positions() == many[1].get_positions(), "200 strands: threaded equals single-threaded")

	print("RESULT: ", "PASS" if failures == 0 else "FAIL", " (", checks, " checks, ", failures, " failed)")
	quit(0 if failures == 0 else 1)
