extends SceneTree
## Compares the fast ribbon geometry (RibbonKernel) with the plain first version (RibbonGeometry.build_script) on many
## shapes and settings. The index arrays must be identical, the other arrays equal up to rounding.
##   godot --headless --path misc/noa/packages/spline_kit -s tests/ribbon_compare.gd
## Prints the largest difference and "RESULT: PASS" or "RESULT: FAIL".

var failures := 0
var cases := 0
var worst := 0.0


func _line(kind: String, n: int) -> PackedVector3Array:
	var pts := PackedVector3Array()
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	for i in n:
		match kind:
			"wave":
				pts.push_back(Vector3(i * 0.5, 0.0, sin(i * 0.3) * 3.0 + cos(i * 0.11) * 2.0))
			"zigzag":
				pts.push_back(Vector3(i * 0.4, 0.0, 1.5 if i % 2 == 0 else -1.5))
			"straight":
				pts.push_back(Vector3(i * 0.7, 0.2 * i, 0.0))
			"random":
				pts.push_back(Vector3(rng.randf_range(-3, 3), rng.randf_range(-1, 1), rng.randf_range(-3, 3)))
			"circle":
				pts.push_back(Vector3(cos(TAU * i / n) * 4.0, 0.0, sin(TAU * i / n) * 4.0))
			"doubles":
				pts.push_back(Vector3(int(i / 2) * 0.5, 0.0, sin(int(i / 2) * 0.4)))
			"reverse":
				pts.push_back(Vector3((i if i < n / 2 else n - i) * 0.5, 0.0, 0.0))
	return pts


func _near(a: Variant, b: Variant) -> float:
	if a is PackedVector3Array or a is PackedVector2Array or a is PackedFloat32Array or a is PackedColorArray:
		if a.size() != b.size():
			return INF
		var w := 0.0
		for i in a.size():
			if a is PackedFloat32Array:
				w = maxf(w, absf(a[i] - b[i]))
			elif a is PackedColorArray:
				w = maxf(w, absf(a[i].r - b[i].r) + absf(a[i].g - b[i].g) + absf(a[i].b - b[i].b) + absf(a[i].a - b[i].a))
			else:
				w = maxf(w, (a[i] - b[i]).length())
		return w
	return 0.0


# The two versions round differently, so a triangle that has (almost) no area may be kept by one and dropped by the other.
func _only_degenerate_differ(a: PackedInt32Array, b: PackedInt32Array, verts: PackedVector3Array) -> bool:
	var ta := _triangles(a)
	var tb := _triangles(b)
	for key in ta:
		if not tb.has(key) and _area2(key, verts) > 1e-8:
			return false
	for key in tb:
		if not ta.has(key) and _area2(key, verts) > 1e-8:
			return false
	return true


func _triangles(indices: PackedInt32Array) -> Dictionary:
	var out := {}
	for t in range(0, indices.size(), 3):
		out[Vector3i(indices[t], indices[t + 1], indices[t + 2])] = true
	return out


func _area2(tri: Vector3i, verts: PackedVector3Array) -> float:
	if tri.x >= verts.size() or tri.y >= verts.size() or tri.z >= verts.size():
		return INF
	return (verts[tri.y] - verts[tri.x]).cross(verts[tri.z] - verts[tri.x]).length_squared()


func _compare(label: String, pts: PackedVector3Array, widths: PackedFloat32Array, colors: PackedColorArray, settings: Dictionary) -> void:
	cases += 1
	var a := RibbonGeometry.build_script(pts, widths, colors, settings)
	var b := RibbonGeometry.build_kernel(pts, widths, colors, settings)
	if a.is_empty() or b.is_empty():
		if a.is_empty() != b.is_empty():
			failures += 1
			print("FAIL ", label, ": one is empty")
		return
	var ok := true
	if a["flags"] != b["flags"] or a["vertex_count"] != b["vertex_count"] or absf(a["length"] - b["length"]) > 1e-4 * maxf(1.0, a["length"]):
		ok = false
		print("FAIL ", label, ": flags/count/length ", a["flags"], " ", b["flags"], " ", a["vertex_count"], " ", b["vertex_count"], " ", a["length"], " ", b["length"])
	var aa: Array = a["arrays"]
	var ba: Array = b["arrays"]
	for i in aa.size():
		if aa[i] == null:
			if ba[i] != null:
				ok = false
				print("FAIL ", label, ": array ", i, " should be empty")
			continue
		if i == Mesh.ARRAY_INDEX:
			if aa[i] != ba[i] and not _only_degenerate_differ(aa[i], ba[i], aa[Mesh.ARRAY_VERTEX]):
				ok = false
				print("FAIL ", label, ": indices differ (", (aa[i] as PackedInt32Array).size(), " vs ", (ba[i] as PackedInt32Array).size(), ")")
			continue
		var d := _near(aa[i], ba[i])
		worst = maxf(worst, d if d != INF else 0.0)
		if d > 1e-3:
			ok = false
			print("FAIL ", label, ": array ", i, " differs by ", d)
	if not ok:
		failures += 1


func _initialize() -> void:
	for kind in ["wave", "zigzag", "straight", "random", "circle", "doubles", "reverse"]:
		for n in [2, 3, 5, 40]:
			var pts := _line(kind, n)
			var widths := PackedFloat32Array()
			var colors := PackedColorArray()
			for i in n:
				widths.push_back(0.3 + 0.2 * sin(i))
				colors.push_back(Color(0.1 * (i % 10), 0.5, 1.0 - 0.02 * i, 0.9))
			for loop in [false, true]:
				for view_aligned in [false, true]:
					for corners in [0, 3]:
						for caps in [0, 4]:
							for mode in [0, 1, 2, 3]:
								var settings := {"loop": loop, "view_aligned": view_aligned, "corner_vertices": corners,
										"end_cap_vertices": caps, "texture_mode": mode, "texture_scale": Vector2(0.7, 1.3),
										"normal": Vector3(0.2, 1.0, 0.1).normalized(), "miter_limit": 2.5}
								_compare("%s n=%d loop=%s aligned=%s corners=%d caps=%d mode=%d" % [kind, n, loop, view_aligned, corners, caps, mode], pts, widths, colors, settings)
			# Short or missing width and color arrays use the defaults.
			_compare("%s n=%d short arrays" % [kind, n], pts, PackedFloat32Array([0.5]), PackedColorArray(), {"view_aligned": false, "normal": Vector3.UP})
	print("%d cases, largest difference %.8f, %d failed" % [cases, worst, failures])
	print("RESULT: ", "PASS" if failures == 0 else "FAIL")
	quit(0 if failures == 0 else 1)
