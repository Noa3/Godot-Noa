extends SceneTree
## Runs the solver through a fixed scene (a jump of the pose, then a sphere, a capsule and a plane pressed
## into the tissue, and a teleport) and writes every particle position after every 10th frame to a file.
## Two runs of different code are compared with the "compare" argument, which prints the largest difference.
##   godot --headless --path misc/noa/packages/soft_body_kit -s tests/solver_reference.gd -- write /tmp/ref.bin
##   godot --headless --path misc/noa/packages/soft_body_kit -s tests/solver_reference.gd -- compare /tmp/ref.bin kernel
## "time" prints the time of the step alone (best of 5 runs of 120 frames) on a bigger lattice.


func _make(size_cm: int, depth: int) -> Array:
	var pos := PackedVector3Array()
	var w := PackedFloat32Array()
	for ix in size_cm + 1:
		for iy in size_cm + 1:
			pos.append(Vector3(ix * 0.01, iy * 0.01, 0.0))
			# A band of held particles along one edge, the rest free and a little soft.
			w.append(0.0 if ix == 0 else 0.5 + 0.5 * float(iy % 5) / 4.0)
	var lattice := SoftLattice.build(pos, w, PackedInt32Array(), PackedFloat32Array(), 0, 0.03, 0.02, 4000, depth)
	var solver := SoftSolver.new()
	solver.setup(lattice, 0.03, 4.0, 10.0, 22.0)
	solver.snap(lattice.rest)
	solver.damping = 3.5
	solver.max_offset = 0.1
	solver.particle_radius = 0.01
	var accel := PackedVector3Array()
	accel.resize(solver.count)
	for i in accel.size():
		accel[i] = Vector3(0, -2.0, 0.5 * sin(i))
	solver.particle_acceleration = accel
	solver.external_acceleration = Vector3(0.3, 0.0, -0.2)
	return [lattice, solver]


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	# A last argument "script" or "kernel" forces one version of the step (the default picks by what is faster).
	if args.has("script"):
		SoftSolver.version = 0
	elif args.has("kernel"):
		SoftSolver.version = 1
	var mode := args[0] if args.size() > 0 else "write"
	if mode == "time":
		_time()
		quit()
		return
	var made := _make(14, 2)
	var lattice: SoftLattice = made[0]
	var solver: SoftSolver = made[1]
	var out := PackedVector3Array()
	var jumped := lattice.rest.duplicate()
	for i in jumped.size():
		jumped[i] += Vector3(0, 0.02, 0.01)
	var far := lattice.rest.duplicate()
	for i in far.size():
		far[i] += Vector3(3, 0, 0)
	for frame in 150:
		if frame == 20:
			solver.set_colliders(PackedInt32Array([SoftSolver.COLLIDER_SPHERE, SoftSolver.COLLIDER_CAPSULE, SoftSolver.COLLIDER_PLANE]),
				PackedVector3Array([Vector3(0.07, 0.07, 0.03), Vector3(0.02, 0.02, 0.05), Vector3(0, 0, -0.02)]),
				PackedVector3Array([Vector3.ZERO, Vector3(0.11, 0.09, 0.01), Vector3(0, 0, 1)]),
				PackedFloat32Array([0.04, 0.02, 0.0]))
		if frame == 90:
			solver.set_colliders(PackedInt32Array(), PackedVector3Array(), PackedVector3Array(), PackedFloat32Array())
		if frame == 120:
			solver.set_target(far)
		else:
			solver.set_target(jumped if frame % 40 < 20 else lattice.rest)
		solver.step(1.0 / 60.0, 2 + frame % 3)
		if frame % 10 == 9:
			out.append_array(solver.x)
			out.append(Vector3(solver.last_offset, solver.last_speed, 0))
	print("particles %d edges %d tets %d, %d values" % [solver.count, solver.edges.size() / 2, solver.tets.size() / 4, out.size()])
	if mode == "write":
		var f := FileAccess.open(args[1], FileAccess.WRITE)
		f.store_buffer(var_to_bytes(out))
		f.close()
		print("written")
	else:
		var ref: PackedVector3Array = bytes_to_var(FileAccess.get_file_as_bytes(args[1]))
		var worst := 0.0
		var worst_i := -1
		for i in out.size():
			var d := (out[i] - ref[i]).length()
			if d > worst:
				worst = d
				worst_i = i
		print("largest difference %.9f m (index %d of %d), speed sum last: %.9f vs %.9f" % [worst, worst_i, out.size(), out[out.size() - 1].y, ref[ref.size() - 1].y])
		print("RESULT: ", "PASS" if worst < 1e-4 else "FAIL")
	quit()


func _time() -> void:
	for config in [[24, 1], [30, 2]]:
		var made := _make(config[0], config[1])
		var lattice: SoftLattice = made[0]
		var solver: SoftSolver = made[1]
		solver.set_colliders(PackedInt32Array([SoftSolver.COLLIDER_SPHERE]), PackedVector3Array([Vector3(0.1, 0.1, 0.03)]), PackedVector3Array([Vector3.ZERO]), PackedFloat32Array([0.05]))
		var moved := lattice.rest.duplicate()
		for i in moved.size():
			moved[i] += Vector3(0, 0.02, 0)
		for substeps in [2, 4]:
			var best := INF
			for r in 5:
				var t0 := Time.get_ticks_usec()
				for f in 120:
					solver.set_target(moved if f % 20 < 10 else lattice.rest)
					solver.step(1.0 / 60.0, substeps)
				best = minf(best, float(Time.get_ticks_usec() - t0) / 120.0)
			print("particles %d edges %d tets %d substeps %d: %.0f us per frame" % [solver.count, solver.edges.size() / 2, solver.tets.size() / 4, substeps, best])
