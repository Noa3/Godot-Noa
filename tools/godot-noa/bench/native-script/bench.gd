extends SceneTree
## Runs the same work in typed GDScript, untyped GDScript and engine-call-heavy form
## and prints the time per test. Compare the output of the plain VM run against a run
## with a native GDScript compiler enabled. Results are printed as `name: ms` lines
## and one JSON line at the end.

const ITERATIONS := 2000000
const ENGINE_ITERATIONS := 200000
const REPEATS := 3


func _init() -> void:
	var results := {}
	results["typed_math"] = _best_of(typed_math)
	results["untyped_math"] = _best_of(untyped_math)
	results["typed_vector"] = _best_of(typed_vector)
	results["typed_array"] = _best_of(typed_array)
	results["untyped_dictionary"] = _best_of(untyped_dictionary)
	results["engine_calls"] = _best_of(engine_calls)
	results["particles"] = _best_of(particles)
	for key in results:
		print("%s: %.1f ms" % [key, results[key]])
	print(JSON.stringify(results))
	quit()


func _best_of(p_test: Callable) -> float:
	var best := INF
	for i in REPEATS:
		var start := Time.get_ticks_usec()
		p_test.call()
		best = minf(best, (Time.get_ticks_usec() - start) / 1000.0)
	return best


# Pure number crunching with static types: the best case for native code.
func typed_math() -> float:
	var sum: float = 0.0
	for i: int in ITERATIONS:
		sum += sqrt(float(i)) * 0.5 + float(i % 7)
	return sum


# The same work without any types: everything goes through Variant.
func untyped_math():
	var sum = 0.0
	for i in ITERATIONS:
		sum += sqrt(float(i)) * 0.5 + float(i % 7)
	return sum


func typed_vector() -> Vector2:
	var pos := Vector2.ZERO
	var vel := Vector2(1.0, 0.5)
	for i: int in ITERATIONS:
		pos += vel * 0.016
		if pos.x > 100.0:
			pos.x = 0.0
	return pos


func typed_array() -> int:
	var values: Array[int] = []
	values.resize(10000)
	var total: int = 0
	for r: int in 100:
		for i: int in values.size():
			values[i] = i * r
			total += values[i]
	return total


func untyped_dictionary():
	var table := {}
	for i in 50000:
		table[str(i % 1000)] = i
	var total = 0
	for key in table:
		total += table[key]
	return total


# Mostly engine calls: a faster script language cannot help much here.
func engine_calls() -> int:
	var node := Node2D.new()
	var total := 0
	for i: int in ENGINE_ITERATIONS:
		node.position = Vector2(i, i)
		node.rotation = float(i) * 0.001
		total += int(node.get_global_transform().origin.x)
	node.free()
	return total


# A game-like update loop: typed data, little engine interaction.
func particles() -> float:
	var count := 20000
	var positions := PackedVector2Array()
	var velocities := PackedVector2Array()
	positions.resize(count)
	velocities.resize(count)
	for i: int in count:
		velocities[i] = Vector2(float(i % 13) - 6.0, float(i % 7) - 3.0)
	for step: int in 50:
		for i: int in count:
			var p := positions[i] + velocities[i] * 0.016
			if p.length_squared() > 10000.0:
				p = Vector2.ZERO
			positions[i] = p
	return positions[count - 1].x
