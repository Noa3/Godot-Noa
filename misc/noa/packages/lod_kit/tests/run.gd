extends SceneTree
## Checks of the LOD Kit without a window:
##   godot --headless --path misc/noa/packages/lod_kit -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.
## The shader arithmetic is checked through its CPU twins in ImpostorMath; what the GPU draws is
## checked with the demo scene (see README).

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	_test_frames()
	_test_bands()
	_test_dither()
	_test_basis()
	_test_globals()
	_test_forest()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func _test_frames() -> void:
	for grid in [4, 8, 12]:
		for i in grid:
			for j in grid:
				var d := ImpostorMath.frame_dir(i, j, grid)
				check(absf(d.length() - 1.0) < 1e-5, "frame_dir is a unit vector (%d,%d,%d)" % [grid, i, j])
				check(d.y >= 0.0, "frame_dir stays on the upper hemisphere (%d,%d,%d)" % [grid, i, j])
				var cell := ImpostorMath.oct_cell(d, grid)
				check(absf(cell.x - i) < 1e-3 and absf(cell.y - j) < 1e-3,
						"oct_cell inverts frame_dir (%d,%d,%d) -> %s" % [grid, i, j, cell])
	# the centre frame looks straight down, the corners look along the horizon
	var centre := ImpostorMath.frame_dir(3, 3, 7)
	check(centre.y > 0.999, "centre frame looks from above")
	var corner := ImpostorMath.frame_dir(0, 0, 7)
	check(corner.y < 0.01, "corner frame looks along the horizon")


func _test_bands() -> void:
	var near_band := Vector4(0.0, 0.0, 130.0, 150.0)
	var far_band := Vector4(130.0, 150.0, 0.0, 0.0)
	for height in [8.0, 25.0, 60.0]:
		var near_scaled := ImpostorMath.band_for_height(near_band, height)
		var far_scaled := ImpostorMath.band_for_height(far_band, height)
		check(near_scaled.z == far_scaled.x and near_scaled.w == far_scaled.y,
				"bands of near and far layer meet (height %s)" % height)
		# between the two layers every pixel is drawn by exactly one of them
		for d in range(0, 400, 7):
			for t in [0.0, 0.1, 0.37, 0.5, 0.63, 0.9, 0.999]:
				var a := ImpostorMath.keep(near_scaled, float(d), t)
				var b := ImpostorMath.keep(far_scaled, float(d), t)
				check(a != b, "exactly one layer draws d=%d t=%s height=%s" % [d, t, height])
	var small := ImpostorMath.band_for_height(near_band, 1.0)
	check(is_equal_approx(small.z, 130.0 * 0.35), "small objects switch at 35 percent of the distance")
	var large := ImpostorMath.band_for_height(near_band, 500.0)
	check(is_equal_approx(large.z, 130.0 * 1.6), "large objects switch at most at 160 percent of the distance")
	check(ImpostorMath.band_for_height(Vector4(0, 0, 0, 0), 30.0).w == 0.0, "an unused out-band stays unused")


func _test_dither() -> void:
	var sum := 0.0
	var count := 0
	for y in 64:
		for x in 64:
			var t := ImpostorMath.dither(Vector2(x, y))
			check(t >= 0.0 and t < 1.0, "dither in [0,1) at %d,%d" % [x, y])
			sum += t
			count += 1
	check(absf(sum / count - 0.5) < 0.05, "dither is evenly spread (mean %f)" % (sum / count))
	# about half of the pixels survive halfway through the fade
	var kept := 0
	var band := Vector4(0.0, 0.0, 100.0, 200.0)
	for y in 64:
		for x in 64:
			if ImpostorMath.keep(band, 150.0, ImpostorMath.dither(Vector2(x, y))):
				kept += 1
	check(absf(kept / 4096.0 - 0.5) < 0.06, "half of the pixels stay in the middle of a fade (%d)" % kept)


func _test_basis() -> void:
	for d in [Vector3(0, 1, 0), Vector3(1, 1, 0).normalized(), Vector3(0.3, 0.2, -0.9).normalized()]:
		var basis := ImpostorMath.capture_basis(d)
		check(basis.is_conformal() and absf(basis.determinant() - 1.0) < 1e-4, "capture basis is orthogonal for %s" % d)
		check((basis.z - d).length() < 1e-4, "capture camera looks back along the direction for %s" % d)


func _test_globals() -> void:
	LodGlobals.declare()
	check(ProjectSettings.has_setting("shader_globals/lod_camera"), "lod_camera is declared in the project settings")
	LodGlobals.set_camera(Vector3(1.0, 2.0, 3.0))


func _test_forest() -> void:
	# a forest without baked atlas must refuse to build and not crash
	var forest := LodForest.new()
	root.add_child(forest)
	var transforms: Array[Transform3D] = [Transform3D(Basis.IDENTITY, Vector3(5, 0, 5))]
	forest.build(transforms, PackedInt32Array([0]))  # prints one error on purpose
	check(forest.get_instance_count() == 0, "a forest without atlas has no instances")
	var chunk_a := LodForest.chunk_key(Vector3(10.0, 0.0, 10.0), 128.0)
	var chunk_b := LodForest.chunk_key(Vector3(120.0, 0.0, 120.0), 128.0)
	var chunk_c := LodForest.chunk_key(Vector3(130.0, 0.0, 10.0), 128.0)
	check(chunk_a == chunk_b, "points in one chunk share a key")
	check(chunk_a != chunk_c, "points in different chunks differ")
	forest.queue_free()
