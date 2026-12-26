extends SceneTree

# Compares one loop in a script against the same work through Parallel.collect() and Parallel.for_range().
# Prints the best of several runs in milliseconds. The work per item is small on purpose (a square root
# and a few multiplications); the more work an item has, the closer the speed-up gets to the number of cores.

const RUNS := 5


func _init() -> void:
	print("Threads in the worker pool: ", Parallel.get_thread_count())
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
	var data := PackedFloat32Array()
	data.resize(count)
	for i in count:
		data[i] = i * 0.25

	var sequential := _best(func():
		var out := PackedFloat32Array()
		out.resize(count)
		for i in count:
			var v := data[i]
			out[i] = sqrt(v) * 2.0 + v * 0.5 - 1.0)

	var collected := _best(func():
		var job := Parallel.collect(count, func(from: int, to: int):
			var out := PackedFloat32Array()
			out.resize(to - from)
			for i in range(from, to):
				var v := data[i]
				out[i - from] = sqrt(v) * 2.0 + v * 0.5 - 1.0
			return out)
		job.wait())

	var ranged_target := []
	ranged_target.resize(count)
	var ranged := _best(func():
		var job := Parallel.for_range(count, func(from: int, to: int):
			for i in range(from, to):
				var v := data[i]
				ranged_target[i] = sqrt(v) * 2.0 + v * 0.5 - 1.0, {"writes": [ranged_target]})
		job.wait())

	print("%8d items: loop %8.2f ms | collect %8.2f ms (x%.2f) | for_range into Array %8.2f ms (x%.2f)" % [
		count, sequential, collected, sequential / maxf(collected, 0.001), ranged, sequential / maxf(ranged, 0.001)])
