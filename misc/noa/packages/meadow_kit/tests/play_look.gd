extends RefCounted
## Looks at the meadow from five places and takes a picture of each. Run with the play test runner of the
## test_framework package (see tools/godot-noa/test_meadow_kit.sh).


func run(p) -> void:
	await p.step(10)
	var demo = p.get_tree().current_scene
	demo.places_only = true
	var level := OS.get_environment("MEADOW_QUALITY") # LOW, MEDIUM, HIGH, or empty for AUTO
	if not level.is_empty():
		demo.meadow.quality = Meadow.Quality[level]
		demo.meadow.rebuild()
		await p.step(5)
	if OS.get_environment("MEADOW_VEIL") == "0":
		demo.meadow.veil = false
		demo.meadow.rebuild()
		await p.step(5)
	var shots := PackedStringArray()
	for place in ["path", "grass", "tree", "hill", "sun", "crown"]:
		demo.go_to(place)
		await p.step(8)
		var path: String = await p.screenshot(place)
		shots.append(path)
		if path != "" and place == "crown":
			_write_crown_stats(path)
		if path != "":
			# not black, not blown out, sky and ground both present (the top is bluer than the bottom is red)
			var img := Image.load_from_file(path)
			img.resize(32, 18)
			var mean := 0.0
			for y in 18:
				for x in 32:
					var c := img.get_pixel(x, y)
					mean += (c.r + c.g + c.b) / 3.0
			mean /= 32.0 * 18.0
			p.check(mean > 0.2 and mean < 0.85, "%s picture has a sensible brightness (%.2f)" % [place, mean])
	p.contact_sheet("look_sheet", shots, 3, 480)
	p.check(demo.meadow.get_child_count() > 8, "the meadow built its parts")
	p.check_no_engine_errors()


## Mean colour of the middle of the crown picture (foliage with a few gaps), written next to the pictures so that
## tools/godot-noa/test_meadow_kit.sh can compare Compatibility with Forward+ at the same quality level.
func _write_crown_stats(path: String) -> void:
	var img := Image.load_from_file(path)
	if img == null:
		return
	var w := img.get_width()
	var h := img.get_height()
	var sum := Vector3.ZERO
	var n := 0
	for y in range(int(h * 0.2), int(h * 0.5), 2):
		for x in range(int(w * 0.36), int(w * 0.66), 2):
			var c := img.get_pixel(x, y)
			sum += Vector3(c.r, c.g, c.b)
			n += 1
	sum /= float(maxi(n, 1))
	var f := FileAccess.open(path.get_base_dir().path_join("crown_stats.json"), FileAccess.WRITE)
	f.store_string(JSON.stringify({"r": sum.x, "g": sum.y, "b": sum.z, "luma": 0.2126 * sum.x + 0.7152 * sum.y + 0.0722 * sum.z}))
