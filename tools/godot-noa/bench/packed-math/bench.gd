extends SceneTree

# Compares loops in a script with the same work through PackedMath, on one thread and on all threads.
# Run with: godot --headless --path . -s bench.gd   (use an optimized build)

const RUNS := 5


func _init() -> void:
	print("Processors: ", OS.get_processor_count())
	for count in [1000, 10000, 100000, 1000000]:
		_bench(count)
	quit()


func _best(call: Callable) -> float:
	var best := INF
	for r in RUNS:
		var t0 := Time.get_ticks_usec()
		call.call()
		best = minf(best, (Time.get_ticks_usec() - t0) / 1000.0)
	return best


func _bench(count: int) -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 1
	var a := PackedFloat32Array()
	var b := PackedFloat32Array()
	var pos := PackedVector3Array()
	a.resize(count)
	b.resize(count)
	pos.resize(count)
	for i in count:
		a[i] = rng.randf_range(-10, 10)
		b[i] = rng.randf_range(-10, 10)
		pos[i] = Vector3(rng.randf_range(-10, 10), rng.randf_range(-10, 10), rng.randf_range(-10, 10))
	var point := Vector3(1, 2, 3)
	var xf := Transform3D(Basis.from_euler(Vector3(0.3, 0.4, 0.5)), Vector3(5, 6, 7))

	var rows := [
		["add (a + b)", func():
			var out := PackedFloat32Array()
			out.resize(count)
			for i in count:
				out[i] = a[i] + b[i], func(): PackedMath.add(a, b)],
		["sum", func():
			var s := 0.0
			for i in count:
				s += a[i], func(): PackedMath.sum(a)],
		["distance to point", func():
			var out := PackedFloat32Array()
			out.resize(count)
			for i in count:
				out[i] = pos[i].distance_to(point), func(): PackedMath.vec3_distance_to(pos, point)],
		["transform", func():
			var out := PackedVector3Array()
			out.resize(count)
			for i in count:
				out[i] = xf * pos[i], func(): PackedMath.vec3_transform(pos, xf)],
	]
	print("--- %d items" % count)
	for row in rows:
		var loop := _best(row[1])
		PackedMath.parallel_threshold = -1
		var one := _best(row[2])
		PackedMath.parallel_threshold = 32768
		var all := _best(row[2])
		print("%-18s loop %9.3f ms | PackedMath 1 thread %8.3f ms (x%.0f) | all threads %8.3f ms (x%.0f)" % [
			row[0], loop, one, loop / maxf(one, 0.0001), all, loop / maxf(all, 0.0001)])
