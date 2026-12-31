extends SceneTree
## Checks of the Fluid Kit.
##   godot --headless --path misc/noa/packages/fluid_kit -s tests/run.gd        (CPU solver only)
##   godot --path misc/noa/packages/fluid_kit --rendering-method forward_plus -s tests/run.gd   (with a window: GPU solver too)
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)
	else:
		print("ok:   ", what)


func make_solver(gpu: bool, settings: FluidSettings, dim: int, bmin: Vector3, bmax: Vector3, capacity: int, colliders: Array, gravity: Vector3) -> FluidSolver:
	var s: FluidSolver = FluidSolverGPU.new() if gpu else FluidSolverCPU.new()
	s.substeps = 2
	s.iterations = 3
	s.configure(settings, dim, bmin, bmax, capacity, gravity)
	if gpu:
		(s as FluidSolverGPU).setup_gpu(1.0, false, false)
	s.set_colliders(colliders)
	return s


func block(spacing: float, origin: Vector3, count: Vector3i) -> PackedVector3Array:
	var out := PackedVector3Array()
	for z in count.z:
		for y in count.y:
			for x in count.x:
				out.append(origin + Vector3((x + 0.5) * spacing, (y + 0.5) * spacing, (z + 0.5) * spacing))
	return out


func run_steps(s: FluidSolver, frames: int, gpu: bool, collect_from := 0) -> Vector3:
	var fsum := Vector3.ZERO
	var fcount := 0
	for f in frames:
		s.step(1.0 / 60.0)
		if gpu:
			await process_frame
		var fz := s.take_collider_forces(1.0 / 60.0)
		if f >= collect_from and fz.size() >= 3:
			fsum += Vector3(fz[0], fz[1], fz[2])
			fcount += 1
	return fsum / maxf(fcount, 1.0)


func stats(s: FluidSolver) -> Dictionary:
	var p := s.read_positions()
	var lo := Vector3(1e9, 1e9, 1e9)
	var hi := Vector3(-1e9, -1e9, -1e9)
	var mean := Vector3.ZERO
	for q in p:
		lo = lo.min(q)
		hi = hi.max(q)
		mean += q
	var v := s.read_velocities()
	var vmax := 0.0
	for w in v:
		vmax = maxf(vmax, w.length())
	return {"n": p.size(), "lo": lo, "hi": hi, "mean": mean / maxf(p.size(), 1.0), "vmax": vmax}


func _initialize() -> void:
	Engine.max_physics_steps_per_frame = 1
	test_math()
	test_colliders()
	test_settings()
	await test_cpu_solver()
	await test_nodes_cpu()
	if FluidSolverGPU.is_supported():
		await test_gpu()
	else:
		print("note: no RenderingDevice (headless or Compatibility renderer): GPU checks skipped")
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(1 if failures > 0 else 0)


func test_math() -> void:
	for dim in [2, 3]:
		var spacing := 0.02
		var h := spacing * (2.0 if dim == 3 else 2.5)
		var sum := FluidMath.lattice_sum(spacing, h, dim)
		var coef := FluidMath.poly6_coef(h, dim)
		# The kernel is normalized: summed over a fine lattice (spacing small) it integrates to 1 per volume.
		var fine := 0.002
		var integral := FluidMath.lattice_sum(fine, h, dim) * pow(fine, dim)
		check(absf(integral - 1.0) < 0.03, "poly6 integrates to 1 in %dD (%.3f)" % [dim, integral])
		check(sum > 0.0 and FluidMath.lattice_neighbours(spacing, h, dim) > (10 if dim == 3 else 6), "%dD has neighbors at rest" % dim)
		check(coef > 0.0 and FluidMath.spiky_coef(h, dim) < 0.0, "kernel constants have the right signs in %dD" % dim)


func test_colliders() -> void:
	var sphere := FluidSolver.make_collider(FluidSolver.COLLIDER_SPHERE, 0, Vector3(1, 0, 0), Basis.IDENTITY, 0.5, Vector3.ZERO)
	check(is_equal_approx(FluidSolver.collider_sdf(sphere, Vector3(2, 0, 0)), 0.5), "sphere distance")
	var box := FluidSolver.make_collider(FluidSolver.COLLIDER_BOX, 0, Vector3.ZERO, Basis(Vector3.UP, 0.7), 0.0, Vector3(1, 2, 3))
	check(FluidSolver.collider_sdf(box, Vector3.ZERO) < 0.0, "box inside is negative")
	check(is_equal_approx(FluidSolver.collider_sdf(box, Basis(Vector3.UP, 0.7) * Vector3(2, 0, 0)), 1.0), "rotated box distance along its own axis")
	var cap := FluidSolver.make_collider(FluidSolver.COLLIDER_CAPSULE, 0, Vector3.ZERO, Basis.IDENTITY, 0.25, Vector3(1.0, 0, 0))
	check(is_equal_approx(FluidSolver.collider_sdf(cap, Vector3(0, 1.5, 0)), 0.25), "capsule end distance")
	var cyl := FluidSolver.make_collider(FluidSolver.COLLIDER_CYLINDER, 0, Vector3.ZERO, Basis.IDENTITY, 0.5, Vector3(1.0, 0, 0))
	check(is_equal_approx(FluidSolver.collider_sdf(cyl, Vector3(1.5, 0, 0)), 1.0), "cylinder side distance")
	var plane := FluidSolver.make_plane(Vector3(0, 1, 0), 2.0)
	check(is_equal_approx(FluidSolver.collider_sdf(plane, Vector3(5, 3, 1)), 1.0), "plane distance")
	var enc := FluidSolver.encode_colliders([box, plane])
	check(enc.size() == 64 and enc[0] == 1.0 and enc[32] == 3.0 and is_equal_approx(enc[43], 2.0), "collider block layout")
	var a := FluidCollider3D.new()
	a.shape = FluidCollider3D.Shape.CAPSULE
	a.radius = 0.2
	a.height = 1.0
	var d: Array = a.get_descriptions()
	check(d.size() == 1 and is_equal_approx(d[0]["extents"].x, 0.3), "capsule half height excludes the caps")
	a.free()


func test_settings() -> void:
	var w := FluidSettings.water()
	var s := FluidSettings.slime()
	var l := FluidSettings.lava()
	check(s.viscosity > w.viscosity * 5.0 and l.viscosity > s.viscosity, "slime is thicker than water, lava thicker than slime")
	check(l.glow_energy > 0.0 and w.glow_energy == 0.0, "only lava glows")
	check(FluidSettings.from_preset(FluidSettings.Preset.BLOOD).opacity > 0.5, "blood is opaque")


func test_cpu_solver() -> void:
	# A block of water on a floor: the floor feels the weight, the volume is kept, nothing explodes (3D).
	var settings := FluidSettings.water()
	settings.particle_spacing = 0.04
	var floor_plane := FluidSolver.make_plane(Vector3.UP, 0.0)
	var s := make_solver(false, settings, 3, Vector3(-0.2, 0.0, -0.2), Vector3(0.2, 0.5, 0.2), 1000, [floor_plane], Vector3(0, -9.81, 0))
	s.spawn(block(0.04, Vector3(-0.1, 0.0, -0.1), Vector3i(5, 3, 5)), PackedVector3Array())
	var weight := 75.0 * s.mass * 9.81
	var f := await run_steps(s, 120, false, 80)
	var st := stats(s)
	check(st["n"] == 75, "no particle lost (%d)" % st["n"])
	check(absf(f.y + weight) < weight * 0.03, "floor carries the weight of the water: %.2f N of %.2f N" % [-f.y, weight])
	check((st["hi"] as Vector3).y < 0.2 and (st["lo"] as Vector3).y >= 0.0, "water stays on the floor (top %.3f)" % (st["hi"] as Vector3).y)
	check(st["vmax"] < 0.5, "water comes to rest (fastest %.3f m/s)" % st["vmax"])

	# 2D: slime spreads less than water under the same start.
	var spread := {}
	for kind in ["water", "slime"]:
		var set2 := FluidSettings.water() if kind == "water" else FluidSettings.slime()
		set2.particle_spacing_2d = 10.0
		var s2 := make_solver(false, set2, 2, Vector3(0, 0, 0), Vector3(600, 300, 0), 600, [FluidSolver.make_plane(Vector3(0, -1, 0), -290.0)], Vector3(0, 980, 0))
		var pts := PackedVector3Array()
		for y in 10:
			for x in 10:
				pts.append(Vector3(20 + x * 10 + 5, 190 + y * 10 + 5, 0))
		s2.spawn(pts, PackedVector3Array())
		await run_steps(s2, 90, false)
		var st2 := stats(s2)
		spread[kind] = ((st2["hi"] as Vector3).x - (st2["lo"] as Vector3).x)
		s2.free_resources()
	check(spread["slime"] < spread["water"] * 0.8, "slime spreads less than water (%.0f vs %.0f px)" % [spread["slime"], spread["water"]])

	# A drain removes liquid, the ring buffer replaces the oldest particles.
	var drain := FluidSolver.make_collider(FluidSolver.COLLIDER_BOX, FluidSolver.FLAG_DRAIN, Vector3(0, 0.05, 0), Basis.IDENTITY, 0.0, Vector3(0.3, 0.05, 0.3))
	var s3 := make_solver(false, settings, 3, Vector3(-0.2, 0.0, -0.2), Vector3(0.2, 0.5, 0.2), 60, [floor_plane, drain], Vector3(0, -9.81, 0))
	s3.spawn(block(0.04, Vector3(-0.1, 0.1, -0.1), Vector3i(5, 2, 5)), PackedVector3Array())
	await run_steps(s3, 60, false)
	check(stats(s3)["n"] == 0, "a drain removes the liquid that reaches it (%d left)" % stats(s3)["n"])
	var s4 := make_solver(false, settings, 3, Vector3(-0.2, 0.0, -0.2), Vector3(0.2, 0.5, 0.2), 20, [], Vector3(0, -9.81, 0))
	s4.spawn(block(0.04, Vector3(-0.1, 0.1, -0.1), Vector3i(5, 2, 5)), PackedVector3Array())
	check(stats(s4)["n"] == 20 and s4.spawned_total == 50, "particle budget: 50 spawned, the 20 newest stay")
	s.free_resources()


func test_nodes_cpu() -> void:
	var vol := FluidVolume3D.new()
	vol.backend = FluidVolume3D.Backend.CPU
	vol.settings.particle_spacing = 0.04
	vol.size = Vector3(0.6, 0.6, 0.6)
	vol.max_particles = 400
	root.add_child(vol)
	var em := FluidEmitter3D.new()
	em.rate = 300.0
	em.speed = 1.0
	em.rotation_degrees = Vector3(-90, 0, 0)
	em.position = Vector3(0, 0.25, 0)
	vol.add_child(em)
	var drain := FluidDrain3D.new()
	drain.box_size = Vector3(0.6, 0.05, 0.6)
	drain.position = Vector3(0, -0.28, 0)
	vol.add_child(drain)
	await process_frame
	check(vol.status == "CPU" and vol.solver is FluidSolverCPU, "volume uses the CPU solver when asked")
	for i in 20:
		await physics_frame
	var n1: int = vol.solver.spawned_total
	check(n1 >= 80 and n1 <= 110, "a jet of 300 particles/s makes about %d particles in a third of a second (%d)" % [100, n1])
	var vel: Vector3 = vol.solver.read_velocities()[0]
	check(vel.y < -0.2, "a jet turned to point down pours down (vy %.2f)" % vel.y)
	for i in 60:
		await physics_frame
	var alive: int = vol.solver.read_positions().size()
	check(alive < vol.solver.spawned_total, "the drain at the bottom removes particles (%d of %d left)" % [alive, vol.solver.spawned_total])
	vol.queue_free()
	await process_frame


func test_gpu() -> void:
	# Same block of water as the CPU check, now on the graphics card, with more particles.
	var settings := FluidSettings.water()
	settings.particle_spacing = 0.02
	var floor_plane := FluidSolver.make_plane(Vector3.UP, 0.0)
	var s := make_solver(true, settings, 3, Vector3(-0.2, 0.0, -0.2), Vector3(0.2, 0.6, 0.2), 4000, [floor_plane], Vector3(0, -9.81, 0))
	await process_frame
	check((s as FluidSolverGPU).ready_on_gpu, "GPU solver is ready (%s)" % (s as FluidSolverGPU).error)
	s.spawn(block(0.02, Vector3(-0.15, 0.0, -0.15), Vector3i(15, 10, 15)), PackedVector3Array())
	var weight := 2250.0 * s.mass * 9.81
	var f := await run_steps(s, 150, true, 110)
	var st := stats(s)
	check(st["n"] == 2250, "GPU: no particle lost (%d)" % st["n"])
	check(absf(f.y + weight) < weight * 0.03, "GPU: floor carries the weight: %.1f N of %.1f N" % [-f.y, weight])
	var expected_top := 2250.0 * pow(0.02, 3.0) / 0.16 + 0.01
	check(absf((st["hi"] as Vector3).y - expected_top) < 0.02, "GPU: water level %.3f, volume says %.3f" % [(st["hi"] as Vector3).y, expected_top])
	check(st["vmax"] < 0.3, "GPU: water comes to rest (fastest %.3f m/s)" % st["vmax"])
	s.free_resources()
	await process_frame

	# Too many particles for the card: one error, then the volume continues on the CPU instead of crashing.
	var big := FluidVolume3D.new()
	big.size = Vector3(0.6, 0.6, 0.6)
	big.max_particles = 900000000
	big.backend = FluidVolume3D.Backend.GPU
	root.add_child(big)
	await process_frame
	for i in 3:
		await physics_frame
	check(big.solver is FluidSolverCPU and big.status == "CPU", "an impossible particle budget falls back to the CPU solver (%s)" % big.status)
	big.queue_free()
	await process_frame

	# A box on the water floats at about the depth its weight needs; a heavy box sinks to the floor.
	for density in [500.0, 2000.0]:
		var y := await floating_box_height(density)
		if density < 1000.0:
			var draft: float = 0.2 - (y - 0.05)
			var wanted: float = 0.1 * density / 1000.0
			check(absf(draft - wanted) < 0.03, "box of density %d floats with %.3f m below the water (%.3f wanted)" % [density, draft, wanted])
		else:
			check(y < 0.13, "box of density %d sinks to the bottom (center at %.3f)" % [density, y])


func floating_box_height(density: float) -> float:
	var vol := FluidVolume3D.new()
	vol.settings = FluidSettings.water()
	vol.size = Vector3(0.4, 0.5, 0.4)
	vol.position = Vector3(0, 0.25, 0)
	vol.look = FluidVolume3D.Look.PARTICLES
	vol.max_particles = 8000
	vol.backend = FluidVolume3D.Backend.GPU
	root.add_child(vol)
	var tank_floor := StaticBody3D.new()
	var fs := CollisionShape3D.new()
	var fbox := BoxShape3D.new()
	fbox.size = Vector3(1, 0.2, 1)
	fs.shape = fbox
	tank_floor.add_child(fs)
	tank_floor.position = Vector3(0, -0.1, 0)
	root.add_child(tank_floor)
	var ground := FluidCollider3D.new()
	ground.shape = FluidCollider3D.Shape.PLANE
	ground.position = Vector3(0, 0.0, 0)
	root.add_child(ground)
	await process_frame
	await process_frame
	vol.fill_box(AABB(Vector3(-0.2, 0.0, -0.2), Vector3(0.4, 0.2, 0.4)))
	for i in 90:
		await physics_frame
	var rb := RigidBody3D.new()
	var cs := CollisionShape3D.new()
	var bs := BoxShape3D.new()
	bs.size = Vector3.ONE * 0.1
	cs.shape = bs
	rb.add_child(cs)
	rb.mass = density * 0.001
	rb.position = Vector3(0, 0.26, 0)
	root.add_child(rb)
	var fc := FluidCollider3D.new()
	fc.shape = FluidCollider3D.Shape.BOX
	fc.box_size = Vector3.ONE * 0.1
	fc.body = rb
	rb.add_child(fc)
	var samples := PackedFloat32Array()
	for f in 480:
		await physics_frame
		if f % 60 == 59:
			print("      box density %d: t=%.1f s, centre %.3f m" % [density, (f + 1) / 60.0, rb.position.y])
		if f >= 240:
			samples.append(rb.position.y)
	# The median: a heavy box dropped into the splash may tumble and hop for a moment, which a mean would show.
	samples.sort()
	var result := samples[samples.size() / 2]
	vol.queue_free()
	rb.queue_free()
	tank_floor.queue_free()
	ground.queue_free()
	await process_frame
	return result
