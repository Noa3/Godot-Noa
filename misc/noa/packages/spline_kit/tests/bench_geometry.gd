extends SceneTree
## Cost of the Spline Kit's mesh building, in milliseconds per call (best of 5 rounds):
##   godot --headless --path misc/noa/packages/spline_kit -s tests/bench_geometry.gd
## Use an optimised build (scons optimize=speed). Run it from an export as well to see the native code (put the
## script in a scene of a project that has the addon; the export translates the @native functions of RibbonKernel).
## Every line has a checksum of the result, so that a change of the code can show that the result stayed the same.

const ROUNDS := 5


func _time(label: String, calls: int, work: Callable) -> void:
	var best := INF
	var checksum := 0
	for r in range(ROUNDS):
		var start := Time.get_ticks_usec()
		for i in range(calls):
			checksum = work.call()
		best = minf(best, float(Time.get_ticks_usec() - start) / 1000.0 / calls)
	print("%-52s %9.3f ms   check %d" % [label, best, checksum])


func _hash_arrays(arrays: Array) -> int:
	var h := 17
	for a in arrays:
		if a is PackedVector3Array or a is PackedVector2Array or a is PackedFloat32Array or a is PackedColorArray or a is PackedInt32Array:
			h = h * 31 + hash(a)
	return h


func _initialize() -> void:
	await process_frame
	# Ribbon geometry: a wavy line of N points; the reference is the plain script version.
	for n in [20, 100, 400]:
		var pts := PackedVector3Array()
		var widths := PackedFloat32Array()
		var colors := PackedColorArray()
		for i in range(n):
			pts.push_back(Vector3(i * 0.5, 0.0, sin(i * 0.3) * 3.0 + cos(i * 0.11) * 2.0))
			widths.push_back(0.5 + 0.2 * sin(i * 0.2))
			colors.push_back(Color(1, 1, 1, 1.0 - float(i) / n))
		for case in [["flat plain", {"view_aligned": false, "normal": Vector3.UP, "texture_mode": 1, "texture_scale": Vector2(1, 1)}],
				["flat round", {"view_aligned": false, "normal": Vector3.UP, "texture_mode": 1, "texture_scale": Vector2(1, 1), "corner_vertices": 4, "end_cap_vertices": 4}],
				["billboard round", {"view_aligned": true, "texture_mode": 1, "texture_scale": Vector2(1, 1), "corner_vertices": 4, "end_cap_vertices": 4}]]:
			var settings: Dictionary = case[1]
			_time("RibbonGeometry.build_script %s, %d points" % [case[0], n], 20, func() -> int:
				var built := RibbonGeometry.build_script(pts, widths, colors, settings)
				return _hash_arrays(built["arrays"]))
			_time("RibbonGeometry.build_kernel %s, %d points" % [case[0], n], 20, func() -> int:
				var built := RibbonGeometry.build_kernel(pts, widths, colors, settings)
				return _hash_arrays(built["arrays"]))

	# Sweep: a road along a curve with N rings.
	for n in [50, 500]:
		var frames: Array[Transform3D] = []
		var distances := PackedFloat32Array()
		for i in range(n):
			var t := Transform3D(Basis.from_euler(Vector3(0, sin(i * 0.05) * 0.5, 0)), Vector3(i * 2.0, sin(i * 0.1), cos(i * 0.07) * 5.0))
			frames.push_back(t)
			distances.push_back(i * 2.0)
		var profile := SplineProfile.road(6.0, 0.2, 0.3)
		_time("SplineSweep.sweep road, %d rings" % n, 10, func() -> int:
			var surfaces := SplineSweep.sweep(profile, frames, distances, PackedFloat32Array(), PackedFloat32Array(), {"uv_scale": Vector2(4, 1)})
			var h := 0
			for s in surfaces:
				h = h * 31 + _hash_arrays(s.to_arrays())
			return h)
		var pipe := SplineProfile.pipe(0.5, 12)
		_time("SplineSweep.sweep pipe, %d rings" % n, 10, func() -> int:
			var surfaces := SplineSweep.sweep(pipe, frames, distances, PackedFloat32Array(), PackedFloat32Array(), {})
			var h := 0
			for s in surfaces:
				h = h * 31 + _hash_arrays(s.to_arrays())
			return h)

	# Whole road node: curve with 40 points, rebuild.
	var holder := Node3D.new()
	root.add_child(holder)
	var path := Path3D.new()
	path.curve = Curve3D.new()
	for i in range(40):
		path.curve.add_point(Vector3(i * 25.0, sin(i * 0.3) * 2.0, cos(i * 0.2) * 30.0))
	holder.add_child(path)
	var road := SplineMesh3D.new()
	road.profile = SplineProfile.road(6.0, 0.2, 0.3)
	road.segment_length = 2.0
	path.add_child(road)
	_time("SplineMesh3D.rebuild road 1 km (no ground)", 3, func() -> int:
		road.rebuild()
		return road.get_triangle_count())

	# Trail: one rebuild per frame with the full tail.
	var mover := Node3D.new()
	root.add_child(mover)
	var trail := RibbonTrail3D.new()
	trail.time = 2.0
	trail.min_vertex_distance = 0.1
	mover.add_child(trail)
	for i in range(240):
		mover.global_position = Vector3(i * 0.05, 0, sin(i * 0.1) * 2.0)
		trail._process(1.0 / 120.0)
	print("trail points: ", trail.get_point_count())
	_time("RibbonTrail3D.rebuild (once per frame)", 100, func() -> int:
		trail.rebuild()
		return trail.get_point_count())
	quit()
