extends "res://tests/island_test.gd"
## How many views does the full sphere need to match the hemisphere seen from above and from the side?
##   godot --rendering-driver vulkan --path misc/noa/packages/lod_kit -s tests/density_test.gd


func _initialize() -> void:
	if DisplayServer.get_name() == "headless":
		print("SKIP: needs a renderer")
		quit(0)
		return
	await process_frame
	LodGlobals.declare()
	var poses := {"above": Vector3(0, 40, 60), "side": Vector3(0, 0, 70), "below": Vector3(0, -40, 60)}
	var models := {}
	for pose: String in poses:
		models[pose] = await _render(poses[pose], null, null)
	var cases := [["hemisphere", 8, false], ["sphere", 8, true], ["sphere", 11, true], ["sphere", 12, true], ["sphere", 16, true]]
	for c in cases:
		var island := make_island()
		root.add_child(island)
		var grid: int = c[1]
		var atlas: ImpostorAtlas = await ImpostorBaker.bake(root, [island], grid, 96, 1, Callable(),
				{"sphere": c[2], "depth": false, "page_frames": 8})
		island.queue_free()
		var views := atlas.get_frame_count()
		var mb := float(views * 96 * 96 * 4 * 2) / 1048576.0
		var line := "%-10s grid %2d: %3d views, %5.1f MB raw (%4.1f MB BC7)" % [c[0], grid, views, mb, mb / 4.0]
		for pose: String in poses:
			var image := await _render(poses[pose], atlas, null)
			line += "   %s %.3f" % [pose, _iou(models[pose], image)]
		print(line)
	quit(0)
