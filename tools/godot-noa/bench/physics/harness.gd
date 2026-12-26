extends RefCounted

# Shared helpers: one line per result, in the form `RESULT name key=value ...`, which run.py collects.

static func result(scenario: String, values: Dictionary) -> void:
	var parts := PackedStringArray()
	for k in values:
		var v = values[k]
		if v is float:
			parts.append("%s=%.4f" % [k, v])
		else:
			parts.append("%s=%s" % [k, str(v)])
	print("RESULT ", scenario, " ", " ".join(parts))


# Runs `ticks` physics ticks and returns the milliseconds of each tick (wall clock between two physics frames).
static func run_ticks(tree: SceneTree, ticks: int, each: Callable = Callable()) -> PackedFloat32Array:
	var times := PackedFloat32Array()
	var t0 := Time.get_ticks_usec()
	for i in ticks:
		await tree.physics_frame
		var t1 := Time.get_ticks_usec()
		times.append((t1 - t0) / 1000.0)
		t0 = t1
		if each.is_valid():
			each.call(i)
	return times


static func average(a: PackedFloat32Array, from: int = 0) -> float:
	if a.size() <= from:
		return 0.0
	var s := 0.0
	for i in range(from, a.size()):
		s += a[i]
	return s / (a.size() - from)


static func percentile(a: PackedFloat32Array, p: float) -> float:
	if a.is_empty():
		return 0.0
	var c := a.duplicate()
	c.sort()
	return c[clampi(int(p * (c.size() - 1)), 0, c.size() - 1)]
