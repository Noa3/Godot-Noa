extends Node
## Generation time of the five natural surfaces (and any other example named on the command line),
## after a warm-up run, so shader compilation is not counted.
## Usage: godot --path packages/procedural-textures res://tests/time_surfaces.tscn -- [name ...]
## Prints the median of 5 runs in ms for 1024 and 2048 pixels. The time is wall time from the request
## to the finished images (compute plus read-back).

func _ready() -> void:
	await get_tree().process_frame
	var names : Array = Array(OS.get_cmdline_user_args())
	if names.is_empty():
		names = ["rock", "dirt", "cobble", "bark", "sand"]
	print("device: ", RenderingServer.get_video_adapter_name())
	for n in names:
		var line : String = "TIME %-8s" % n
		for log2 in [10, 11]:
			var g : TextureGraph = TextureGraph.new()
			g.recipe_path = "res://addons/noa_textures/examples/%s.ptex" % n
			g.size_log2 = log2
			g.use_cache = false
			await TextureGraphs.generate_now(g, 1 << log2, true)
			var times : Array = []
			for i in 5:
				var t0 : int = Time.get_ticks_usec()
				var r = await TextureGraphs.generate_now(g, 1 << log2, true)
				if r == null:
					break
				times.append((Time.get_ticks_usec() - t0) / 1000.0)
			times.sort()
			line += "  %d px: %s ms" % [1 << log2, ("%.1f" % times[times.size() / 2]) if not times.is_empty() else "failed"]
		print(line)
	TextureGraphs.shutdown()
	get_tree().quit()
