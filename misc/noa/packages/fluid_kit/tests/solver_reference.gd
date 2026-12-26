extends SceneTree
## The CPU solver against a reference, and its speed.
##   godot --headless --path misc/noa/packages/fluid_kit -s tests/solver_reference.gd -- write FILE
##   godot --headless --path misc/noa/packages/fluid_kit -s tests/solver_reference.gd -- compare FILE [kernel|script]
##   godot --headless --path misc/noa/packages/fluid_kit -s tests/solver_reference.gd -- time [kernel|script]
##   godot --headless --path misc/noa/packages/fluid_kit -s tests/solver_reference.gd -- diff
## "diff" runs the script and the kernel side by side and prints how far apart the particles are after every frame
## (needs native code to mean anything).
## "write" runs two deterministic scenes (3D and 2D) and stores the particles after 10 and after 60 frames, "compare"
## runs them again. In 3D after 10 frames every particle must be where it was (within 0.05 particle spacings: the
## native kernel calculates with 32 bit floats, the script with 64 bit); the simulation is chaotic, so after 60 frames
## (and in the splash of the 2D scene) only the centre of mass, the speed and the extent of the liquid are compared. Prints RESULT: PASS or RESULT: FAIL.
## An exported game with native functions runs the kernel; the editor runs the script version.

const STRICT_FRAMES := 10
const LONG_FRAMES := 60


func _scene(dim: int) -> FluidSolverCPU:
	var settings := FluidSettings.new()
	var s := FluidSolverCPU.new()
	s.substeps = 2
	s.iterations = 3
	var colliders: Array = []
	var points := PackedVector3Array()
	if dim == 3:
		s.configure(settings, 3, Vector3.ZERO, Vector3(0.8, 0.8, 0.8), 4000, Vector3(0, -9.81, 0))
		colliders.append(FluidSolver.make_collider(FluidSolver.COLLIDER_SPHERE, 0, Vector3(0.4, 0.18, 0.4), Basis.IDENTITY, 0.1, Vector3.ZERO))
		for z in 12:
			for y in 16:
				for x in 16:
					points.append(Vector3(0.2 + (x + 0.5) * s.spacing, 0.3 + (y + 0.5) * s.spacing, 0.2 + (z + 0.5) * s.spacing))
	else:
		s.configure(settings, 2, Vector3.ZERO, Vector3(400, 300, 0), 2000, Vector3(0, 980.0, 0))
		s.gravity = Vector3(0, -980.0, 0)
		colliders.append(FluidSolver.make_collider(FluidSolver.COLLIDER_SPHERE, 0, Vector3(200, 100, 0), Basis.IDENTITY, 30.0, Vector3.ZERO))
		for y in 25:
			for x in 40:
				points.append(Vector3(60 + (x + 0.5) * s.spacing, 140 + (y + 0.5) * s.spacing, 0))
	s.set_colliders(colliders)
	s.spawn(points, PackedVector3Array())
	return s


func _run(dim: int) -> Array:
	var s := _scene(dim)
	var snaps: Array = []
	var force := PackedFloat32Array([0.0, 0.0, 0.0, 0.0, 0.0, 0.0])
	for f in LONG_FRAMES:
		s.step(1.0 / 60.0)
		var fz := s.take_collider_forces(1.0 / 60.0)
		if f < STRICT_FRAMES:
			for k in 6:
				force[k] += fz[k]
		if f + 1 == STRICT_FRAMES or f + 1 == LONG_FRAMES:
			snaps.append([s.read_positions(), s.read_velocities()])
	return [snaps, s.spacing, force]


func _summary(pos: PackedVector3Array, vel: PackedVector3Array) -> Dictionary:
	var mean := Vector3.ZERO
	var lo := Vector3(1e9, 1e9, 1e9)
	var hi := Vector3(-1e9, -1e9, -1e9)
	for p in pos:
		mean += p
		lo = lo.min(p)
		hi = hi.max(p)
	var speed := 0.0
	for v in vel:
		speed += v.length()
	return {"mean": mean / maxf(pos.size(), 1), "lo": lo, "hi": hi, "speed": speed / maxf(vel.size(), 1)}


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	var mode: String = args[0] if args.size() > 0 else "time"
	var which := ""
	if mode == "compare":
		which = args[2] if args.size() > 2 else ""
	elif mode == "time":
		which = args[1] if args.size() > 1 else ""
	if which == "script":
		FluidSolverCPU.version = 0
	elif which == "kernel":
		FluidSolverCPU.version = 1
	match mode:
		"write":
			var out := FileAccess.open(args[1], FileAccess.WRITE)
			for dim in [3, 2]:
				var r := _run(dim)
				out.store_var(r[0])
				out.store_var(r[2])
			out.close()
			print("written ", args[1])
		"compare":
			var inp := FileAccess.open(args[1], FileAccess.READ)
			var ok := true
			for dim in [3, 2]:
				var r := _run(dim)
				var ref: Array = inp.get_var()
				var ref_force: PackedFloat32Array = inp.get_var()
				var snaps: Array = r[0]
				var spacing: float = r[1]
				var pos: PackedVector3Array = snaps[0][0]
				var pos_ref: PackedVector3Array = ref[0][0]
				if pos.size() != pos_ref.size():
					print(dim, "D: particle count ", pos.size(), " vs ", pos_ref.size())
					ok = false
					continue
				var worst := 0.0
				for i in pos.size():
					worst = maxf(worst, pos[i].distance_to(pos_ref[i]) / spacing)
				var a := _summary(snaps[1][0], snaps[1][1])
				var b := _summary(ref[1][0], ref[1][1])
				var centre: float = (a["mean"] - b["mean"]).length() / spacing
				var extent: float = maxf((a["lo"] - b["lo"]).length(), (a["hi"] - b["hi"]).length()) / spacing
				var speed: float = absf(a["speed"] - b["speed"]) / maxf(b["speed"], 1e-6)
				print("%dD: %d particles; after %d frames largest difference %.5f spacings; after %d frames centre of mass %.3f spacings, extent %.3f spacings, mean speed %.1f %%" % [dim, pos.size(), STRICT_FRAMES, worst, LONG_FRAMES, centre, extent, speed * 100.0])
				var force: PackedFloat32Array = r[2]
				var force_diff := 0.0
				var force_size := 0.0
				for k in 6:
					force_diff += absf(force[k] - ref_force[k])
					force_size += absf(ref_force[k])
				print("    impulse on the first collider (first %d frames): %.2f %% difference" % [STRICT_FRAMES, force_diff / maxf(force_size, 1e-9) * 100.0])
				if dim == 3 and (force_diff > 0.02 * force_size or worst > 0.05):
					ok = false
				# The 2D scene is a violent splash (the differences grow by a factor of 4 per frame): only its statistics count.
				if centre > 1.0 or extent > 10.0 or speed > (0.1 if dim == 3 else 0.3):
					ok = false
			print("RESULT: ", "PASS" if ok else "FAIL")
		"diff":
			for dim in [3, 2]:
				var a := _scene(dim)
				var b := _scene(dim)
				for f in 14:
					FluidSolverCPU.version = 0
					a.step(1.0 / 60.0)
					FluidSolverCPU.version = 1
					b.step(1.0 / 60.0)
					var pa := a.read_positions()
					var pb := b.read_positions()
					var worst := 0.0
					for i in pa.size():
						worst = maxf(worst, pa[i].distance_to(pb[i]) / a.spacing)
					var fa := a.take_collider_forces(1.0 / 60.0)
					var fb := b.take_collider_forces(1.0 / 60.0)
					print("%dD frame %d: largest difference %.5f spacings, impulse y %.4f vs %.4f" % [dim, f + 1, worst, fa[1], fb[1]])
		_:
			for dim in [3, 2]:
				var s := _scene(dim)
				for f in 5:
					s.step(1.0 / 60.0)
				var start := Time.get_ticks_usec()
				for f in 20:
					s.step(1.0 / 60.0)
				var us := (Time.get_ticks_usec() - start) / 20.0
				print("%dD, %d particles: %.0f us per frame" % [dim, s.read_positions().size(), us])
	quit()
