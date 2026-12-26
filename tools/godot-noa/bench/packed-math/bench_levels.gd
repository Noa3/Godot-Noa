extends SceneTree

# Times the PackedMath loops that exist for several CPU levels (baseline, avx2, avx512) at every level this CPU has.
# Run with: godot --headless --path . -s bench_levels.gd   (use an optimized build; a debug build is not vectorized)
# Threads are off so that only the instruction set differs.

const RUNS := 15


func _init() -> void:
	print("Detected CPU level: ", PackedMath.get_detected_cpu_level())
	var levels := ["baseline"]
	if PackedMath.get_detected_cpu_level() in ["avx2", "avx512"]:
		levels.append("avx2")
	if PackedMath.get_detected_cpu_level() == "avx512":
		levels.append("avx512")
	PackedMath.parallel_threshold = -1
	for count in [16384, 1048576]:
		_bench(count, levels)
	PackedMath.cpu_level = "auto"
	quit()


func _best(call: Callable) -> float:
	var best := INF
	for r in RUNS:
		var t0 := Time.get_ticks_usec()
		call.call()
		best = minf(best, (Time.get_ticks_usec() - t0) / 1000.0)
	return best


func _bench(count: int, levels: Array) -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 1
	var a := PackedFloat32Array()
	var b := PackedFloat32Array()
	var v3 := PackedVector3Array()
	var v2 := PackedVector2Array()
	a.resize(count)
	b.resize(count)
	v3.resize(count)
	v2.resize(count)
	for i in count:
		a[i] = rng.randf_range(-10, 10)
		b[i] = rng.randf_range(-10, 10)
		v3[i] = Vector3(a[i], b[i], rng.randf_range(-10, 10))
		v2[i] = Vector2(a[i], b[i])
	var xf3 := Transform3D(Basis.from_euler(Vector3(0.3, 0.4, 0.5)), Vector3(5, 6, 7))
	var xf2 := Transform2D(0.4, Vector2(3, 4))
	var rows := [
		["sum", func(): PackedMath.sum(a)],
		["dot", func(): PackedMath.dot(a, b)],
		["clamp", func(): PackedMath.clamp(a, -2.0, 3.0)],
		["min", func(): PackedMath.min(a, b)],
		["vec3_length", func(): PackedMath.vec3_length(v3)],
		["vec3_distance_to", func(): PackedMath.vec3_distance_to(v3, Vector3(1, 2, 3))],
		["vec3_transform", func(): PackedMath.vec3_transform(v3, xf3)],
		["vec2_length", func(): PackedMath.vec2_length(v2)],
		["vec2_transform", func(): PackedMath.vec2_transform(v2, xf2)],
	]
	print("--- %d elements, ns per element" % count)
	var head := "%-18s" % "operation"
	for level in levels:
		head += "%10s" % level
	print(head)
	for row in rows:
		var line := "%-18s" % row[0]
		for level in levels:
			PackedMath.cpu_level = level
			line += "%10.3f" % (_best(row[1]) * 1e6 / count)
		print(line)
