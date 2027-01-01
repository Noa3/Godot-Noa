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
	_test_sphere_frames()
	_test_slots()
	_test_bands()
	_test_dither()
	_test_basis()
	_test_globals()
	_test_forest()
	_test_strips()
	_test_alpha_mips()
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
	# the center frame looks straight down, the corners look along the horizon
	var center := ImpostorMath.frame_dir(3, 3, 7)
	check(center.y > 0.999, "center frame looks from above")
	var corner := ImpostorMath.frame_dir(0, 0, 7)
	check(corner.y < 0.01, "corner frame looks along the horizon")


func _test_sphere_frames() -> void:
	for grid in [4, 8, 12]:
		for i in grid:
			for j in grid:
				var d := ImpostorMath.frame_dir(i, j, grid, true)
				check(absf(d.length() - 1.0) < 1e-5, "sphere frame_dir is a unit vector (%d,%d,%d)" % [grid, i, j])
				# oct_cell must give a cell that looks along the same direction (the 4 corners are one point, the bottom pole)
				var cell := ImpostorMath.oct_cell(d, grid, true)
				var back := ImpostorMath.frame_dir(roundi(cell.x), roundi(cell.y), grid, true)
				if absf(cell.x - roundf(cell.x)) < 1e-3 and absf(cell.y - roundf(cell.y)) < 1e-3:
					check(back.dot(d) > 0.9999, "sphere oct_cell inverts frame_dir (%d,%d,%d)" % [grid, i, j])
	# the sphere map reaches both poles and every direction maps to a cell inside the grid
	check(ImpostorMath.frame_dir(3, 3, 7, true).y > 0.999, "sphere center looks from above")
	check(ImpostorMath.frame_dir(0, 0, 7, true).y < -0.999, "sphere corner looks from below")
	var rng := RandomNumberGenerator.new()
	rng.seed = 3
	for n in 200:
		var dir := Vector3(rng.randf_range(-1, 1), rng.randf_range(-1, 1), rng.randf_range(-1, 1)).normalized()
		var c := ImpostorMath.oct_cell(dir, 8, true)
		check(c.x >= -1e-4 and c.y >= -1e-4 and c.x <= 7.0001 and c.y <= 7.0001, "sphere cell is inside the grid %s" % c)
		# the nearest grid cell is within a reasonable angle of the direction
		var nearest := ImpostorMath.frame_dir(clampi(roundi(c.x), 0, 7), clampi(roundi(c.y), 0, 7), 8, true)
		check(nearest.dot(dir) > 0.8, "a baked view is near every direction")


func _test_slots() -> void:
	# first-format atlas: no page_frames and no slots, one layer per variant with the full grid
	var legacy := ImpostorAtlas.new()
	legacy.grid = 4
	legacy.variants.append({"center": Vector3.ZERO, "radius": 1.0, "height": 2.0})
	legacy.variants.append({"center": Vector3.ZERO, "radius": 1.0, "height": 2.0})
	check(legacy.get_page_frames() == 4, "legacy atlas: page is the grid")
	check(legacy.get_slot(1, 5) == 16 + 5, "legacy atlas: identity slots")
	check(legacy.get_frame_count() == 32, "legacy atlas: all views exist")
	var rect := ImpostorMath.slot_rect(legacy.get_slot(1, 5), 4)
	check(rect == Vector3i(1, 1, 1), "legacy atlas: variant is the page, frame k is (k %% grid, k / grid): %s" % rect)
	var table := legacy.make_view_table()
	check(table.get_width() == 16 and table.get_height() == 2, "view table size")
	var px := table.get_pixel(5, 1)
	check(roundi(px.r * 255.0) + 256 * roundi(px.g * 255.0) == 21 and px.b > 0.9, "view table holds the slot")
	# sparse atlas
	var sparse := ImpostorAtlas.new()
	sparse.grid = 4
	sparse.page_frames = 2
	var slots := PackedInt32Array()
	slots.resize(16)
	slots.fill(-1)
	slots[3] = 0
	slots[9] = 1
	sparse.variants.append({"slots": slots})
	check(sparse.get_frame_count() == 2, "sparse atlas counts baked views")
	var st := sparse.make_view_table()
	check(st.get_pixel(0, 0).b < 0.1 and st.get_pixel(3, 0).b > 0.9, "view table marks missing views")
	check(ImpostorMath.slot_rect(5, 2) == Vector3i(1, 1, 0), "slot_rect of a shared page")
	# masks
	var mask := PackedByteArray()
	mask.resize(16)
	mask[5] = 1
	var wide := ImpostorMath.widen_mask(mask, 4, 1)
	var count := 0
	for b in wide:
		count += b
	check(count == 9 and wide[0] == 1 and wide[10] == 1 and wide[15] == 0, "widen_mask adds a ring")
	var views := ImpostorMath.views_from_positions(PackedVector3Array([Vector3(0, 10, 0)]), 8, false)
	var wanted := 0
	for b in views:
		wanted += b
	check(wanted == 4, "a camera straight above needs the four views around the zenith")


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


func _test_strips() -> void:
	# a picture with a block over bands 2 and 3 (rows 16..31 of 64) and a dot in the last band
	var image := Image.create_empty(64, 64, false, Image.FORMAT_RGBA8)
	for y in range(18, 30):
		for x in range(10, 40):
			image.set_pixel(x, y, Color(1, 1, 1, 1))
	image.set_pixel(60, 63, Color(1, 1, 1, 0.3))  # below the coverage that can be drawn: ignored
	image.set_pixel(5, 63, Color(1, 1, 1, 0.9))
	var record := ImpostorMath.strips_of_picture(image)
	check(record.size() == ImpostorMath.STRIP_BANDS * 2, "one record of two bytes per band")
	for m in ImpostorMath.STRIP_BANDS:
		var u0 := record[m * 2]
		var u1 := record[m * 2 + 1]
		match m:
			2, 3:
				check(u0 <= int(10.0 / 64.0 * 255.0) and u1 >= int(40.0 / 64.0 * 255.0), "band %d holds columns 10..39" % m)
				check(u0 > 20 and u1 < 200, "band %d is tight (%d..%d)" % [m, u0, u1])
			7:
				check(u0 <= int(5.0 / 64.0 * 255.0) and u1 >= int(6.0 / 64.0 * 255.0) and u1 < 40, "band 7 holds only the dot at column 5")
			_:
				check(u0 > u1, "band %d is empty" % m)
	image.fill(Color(1, 1, 1, 1))
	record = ImpostorMath.strips_of_picture(image)
	for m in ImpostorMath.STRIP_BANDS:
		check(record[m * 2] == 0 and record[m * 2 + 1] == 255, "a full picture gives full bands")
	for grid in [4, 8]:
		for sphere in [false, true]:
			for i in grid:
				for j in grid:
					var d1 := ImpostorMath.cell_dir(Vector2(i, j), grid, sphere)
					var d2 := ImpostorMath.frame_dir(i, j, grid, sphere)
					check((d1 - d2).length() < 1e-5, "cell_dir agrees with frame_dir at whole cells (%d %d %d %s)" % [grid, i, j, sphere])
	var atlas := ImpostorAtlas.new()
	atlas.grid = 4
	check(not atlas.has_strips(), "an atlas without records has no strips")
	atlas.variants = [{}, {}]
	atlas.strip_bands = 8
	atlas.strips.resize(2 * 9 * 8 * 2)
	check(atlas.has_strips(), "records of the right size count as strips")
	check(atlas.make_strip_table().get_width() == 72 and atlas.make_strip_table().get_height() == 2, "the strip table has a column per patch and band and a row per variant")
	var mesh := ImpostorAtlas.make_strip_mesh(8)
	check(mesh.get_surface_count() == 1 and (mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX] as PackedVector3Array).size() == 32, "the strip mesh has 8 quads")


func _passing(page: Image, level: int) -> int:
	var size := page.get_width()
	var data := page.get_data()
	var offset := page.get_mipmap_offset(level)
	var psize := size >> level
	var n := 0
	for i in psize * psize:
		if data[offset + i * 4 + 3] >= 128:
			n += 1
	return n


func _test_alpha_mips() -> void:
	# sparse foliage: every 4th pixel in a 3 x 3 pattern is solid, about 11 % of the picture; the mip
	# levels average it to an alpha of 0.11 that never passes 0.5 without the boost
	var frame := 32
	var image := Image.create_empty(frame * 2, frame * 2, false, Image.FORMAT_RGBA8)
	for y in frame * 2:
		for x in frame * 2:
			if x % 3 == 0 and y % 3 == 0:
				image.set_pixel(x, y, Color(1, 1, 1, 1))
	image.generate_mipmaps()
	var before := _passing(image, 2)
	var boosted := ImpostorMath.keep_coverage_in_mips(image, frame, 2)
	var after := _passing(boosted, 2)
	var wanted := int(round(0.111 * 8.0 * 8.0 * 4.0))  # level 2: pictures of 8 x 8 texels, four of them
	check(before < wanted / 4, "without the boost the level 2 texels that pass the test are few (%d of about %d)" % [before, wanted])
	check(absi(after - wanted) <= wanted / 3, "the boost keeps the coverage at level 2 (%d, wanted about %d)" % [after, wanted])
	check(boosted.get_mipmap_count() == image.get_mipmap_count() and boosted.get_width() == image.get_width(), "the boosted page keeps its mip chain")
	var level0 := _passing(boosted, 0)
	check(level0 == _passing(image, 0), "level 0 is not touched")
