extends SceneTree
## Times the solver on a lattice of a given size (arguments: sheet size in cm, cell size in mm, depth layers).

func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	var size_cm := int(args[0]) if args.size() > 0 else 24
	var cell := float(args[1]) / 1000.0 if args.size() > 1 else 0.035
	var depth := int(args[2]) if args.size() > 2 else 1
	var pos := PackedVector3Array()
	var w := PackedFloat32Array()
	for ix in size_cm + 1:
		for iy in size_cm + 1:
			pos.append(Vector3(ix * 0.01, iy * 0.01, 0.0))
			w.append(1.0)
	var lattice := SoftLattice.build(pos, w, PackedInt32Array(), PackedFloat32Array(), 0, cell, 0.02, 600, depth)
	var solver := SoftSolver.new()
	solver.setup(lattice, 0.03, 2.6, 7.0, 16.0)
	solver.snap(lattice.rest)
	solver.max_offset = 0.06
	var accel := PackedVector3Array()
	accel.resize(solver.count)
	solver.particle_acceleration = accel
	var moved := lattice.rest.duplicate()
	for i in moved.size():
		moved[i] += Vector3(0, 0.02, 0)
	if args.size() > 3 and args[3] == "noedges":
		solver.edge_rest.resize(0)
	if args.size() > 3 and args[3] == "notets":
		solver.tet_rest.resize(0)
	if args.size() > 3 and args[3] == "none":
		solver.edge_rest.resize(0)
		solver.tet_rest.resize(0)
	var frames := 120
	for sub in [2, 4]:
		var t0 := Time.get_ticks_usec()
		for f in frames:
			solver.set_target(moved if f % 20 < 10 else lattice.rest)
			solver.step(1.0 / 60.0, sub)
		var us := float(Time.get_ticks_usec() - t0) / frames
		print("particles %d edges %d tets %d substeps %d: %.0f us per frame" % [solver.count, solver.edges.size() / 2, solver.tets.size() / 4, sub, us])
	quit()
