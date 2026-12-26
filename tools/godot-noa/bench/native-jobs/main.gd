extends Node

const N := 1000000
const ROUNDS := 3


func work_script(from: int, to: int, data: PackedFloat32Array) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	out.resize(to - from)
	for i in range(from, to):
		var x := data[i]
		var acc := 0.0
		for k in range(20):
			acc += x * 0.001 * k - acc * 0.01
		out[i - from] = acc
	return out


@native
func work_native(from: int, to: int, data: PackedFloat32Array) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	out.resize(to - from)
	for i in range(from, to):
		var x := data[i]
		var acc := 0.0
		for k in range(20):
			acc += x * 0.001 * k - acc * 0.01
		out[i - from] = acc
	return out


func light_script(from: int, to: int, data: PackedFloat32Array) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	out.resize(to - from)
	for i in range(from, to):
		out[i - from] = data[i] * data[i]
	return out


@native
func light_native(from: int, to: int, data: PackedFloat32Array) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	out.resize(to - from)
	for i in range(from, to):
		out[i - from] = data[i] * data[i]
	return out


func _best(label: String, f: Callable) -> PackedFloat32Array:
	var best := 1e18
	var result := PackedFloat32Array()
	for r in range(ROUNDS):
		var t := Time.get_ticks_usec()
		result = f.call()
		best = minf(best, (Time.get_ticks_usec() - t) / 1000.0)
	print("%-34s %9.1f ms" % [label, best])
	return result


func _ready() -> void:
	var data := PackedFloat32Array()
	data.resize(N)
	for i in range(N):
		data[i] = (i % 1000) * 0.5
	print("threads: ", Parallel.get_thread_count(), "  n: ", N)
	var a := _best("loop, script function", func(): return work_script(0, N, data))
	var b := _best("Parallel.collect, script function", func(): return Parallel.collect(N, work_script.bind(data)).wait())
	var c := _best("loop, @native function", func(): return work_native(0, N, data))
	var d := _best("Parallel.collect, @native function", func(): return Parallel.collect(N, work_native.bind(data)).wait())
	print("results equal: ", a == b and a == c and a == d, "  checksum: ", hash(a))
	print("--- light work: one multiplication per element")
	a = _best("loop, script function", func(): return light_script(0, N, data))
	b = _best("Parallel.collect, script function", func(): return Parallel.collect(N, light_script.bind(data)).wait())
	c = _best("loop, @native function", func(): return light_native(0, N, data))
	d = _best("Parallel.collect, @native function", func(): return Parallel.collect(N, light_native.bind(data)).wait())
	print("results equal: ", a == b and a == c and a == d)
	get_tree().quit()
