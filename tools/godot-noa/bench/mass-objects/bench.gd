extends SceneTree

# Moves N objects (position += velocity * delta), three ways, and prints the time of one frame in milliseconds:
#  1. N Node2D with a script (_process each)            - the normal way
#  2. arrays and one loop in a script                   - data oriented, plain script
#  3. arrays and PackedMath                             - data oriented, whole-array calls
# The point is where 2 and 3 start to pay off against 1. Nothing is drawn.

const FRAMES := 30
const DELTA := 1.0 / 60.0


func _init() -> void:
	print("Processors: ", OS.get_processor_count())
	_run.call_deferred()


func _run() -> void:
	for count in [1000, 10000, 100000]:
		var nodes := await _bench_nodes(count)
		var loop := _bench_loop(count)
		PackedMath.parallel_threshold = -1
		var packed_one := _bench_packed(count)
		PackedMath.parallel_threshold = 32768
		var packed_all := _bench_packed(count)
		print("%7d objects | nodes %9.3f ms | array loop %9.3f ms (x%.1f) | PackedMath 1 thread %8.3f ms (x%.1f) | all threads %8.3f ms (x%.1f)" % [
			count, nodes, loop, nodes / loop, packed_one, nodes / packed_one, packed_all, nodes / packed_all])
		var buffer_loop := _bench_buffer_loop(count)
		var buffer_packed := _bench_buffer_packed(count)
		print("        MultiMesh buffer from the positions: script loop %9.3f ms | PackedMath.multimesh_buffer_2d %8.3f ms (x%.1f)" % [
			buffer_loop, buffer_packed, buffer_loop / buffer_packed])
	quit()


func _bench_nodes(count: int) -> float:
	var script := load("res://mover.gd")
	var root_node := Node2D.new()
	root.add_child(root_node)
	var rng := RandomNumberGenerator.new()
	rng.seed = 1
	for i in count:
		var n := Node2D.new()
		n.set_script(script)
		n.position = Vector2(rng.randf_range(0, 1000), rng.randf_range(0, 1000))
		n.velocity = Vector2(rng.randf_range(-100, 100), rng.randf_range(-100, 100))
		root_node.add_child(n)
	await process_frame
	var best := INF
	for f in FRAMES:
		var t0 := Time.get_ticks_usec()
		await process_frame
		best = minf(best, (Time.get_ticks_usec() - t0) / 1000.0)
	root_node.free()
	return best


func _make_data(count: int) -> Array:
	var rng := RandomNumberGenerator.new()
	rng.seed = 1
	var pos := PackedVector2Array()
	var vel := PackedVector2Array()
	pos.resize(count)
	vel.resize(count)
	for i in count:
		pos[i] = Vector2(rng.randf_range(0, 1000), rng.randf_range(0, 1000))
		vel[i] = Vector2(rng.randf_range(-100, 100), rng.randf_range(-100, 100))
	return [pos, vel]


func _bench_loop(count: int) -> float:
	var data := _make_data(count)
	var pos: PackedVector2Array = data[0]
	var vel: PackedVector2Array = data[1]
	var best := INF
	for f in FRAMES:
		var t0 := Time.get_ticks_usec()
		for i in count:
			pos[i] += vel[i] * DELTA
		best = minf(best, (Time.get_ticks_usec() - t0) / 1000.0)
	return best


func _bench_packed(count: int) -> float:
	var data := _make_data(count)
	var pos: PackedVector2Array = data[0]
	var vel: PackedVector2Array = data[1]
	var best := INF
	for f in FRAMES:
		var t0 := Time.get_ticks_usec()
		pos = PackedMath.vec2_add(pos, PackedMath.vec2_scale(vel, DELTA))
		best = minf(best, (Time.get_ticks_usec() - t0) / 1000.0)
	return best


# The positions go into the 8 floats per instance of a 2D MultiMesh buffer.
func _bench_buffer_loop(count: int) -> float:
	var pos: PackedVector2Array = _make_data(count)[0]
	var best := INF
	for f in FRAMES:
		var t0 := Time.get_ticks_usec()
		var buffer := PackedFloat32Array()
		buffer.resize(count * 8)
		for i in count:
			var o := i * 8
			buffer[o] = 1.0
			buffer[o + 3] = pos[i].x
			buffer[o + 5] = 1.0
			buffer[o + 7] = pos[i].y
		best = minf(best, (Time.get_ticks_usec() - t0) / 1000.0)
	return best


func _bench_buffer_packed(count: int) -> float:
	var pos: PackedVector2Array = _make_data(count)[0]
	var best := INF
	for f in FRAMES:
		var t0 := Time.get_ticks_usec()
		var buffer := PackedMath.multimesh_buffer_2d(pos)
		best = minf(best, (Time.get_ticks_usec() - t0) / 1000.0)
	return best
