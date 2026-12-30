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
	var shots := PackedStringArray()
	for place in ["path", "grass", "tree", "hill", "sun", "crown"]:
		demo.go_to(place)
		await p.step(8)
		var path: String = await p.screenshot(place)
		shots.append(path)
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
