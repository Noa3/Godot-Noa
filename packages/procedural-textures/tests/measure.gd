extends Node
## Size and time measurement: generation time per example and the size of the same textures as
## image files. Usage: godot --path . res://tests/measure.tscn -- <output folder> [size_log2] [example name ...]

func _ready() -> void:
	await get_tree().process_frame
	var args : PackedStringArray = OS.get_cmdline_user_args()
	var out : String = args[0] if args.size() > 0 else "/tmp/tg_measure"
	var log2 : int = int(args[1]) if args.size() > 1 else 10
	DirAccess.make_dir_recursive_absolute(out)
	var dir : DirAccess = DirAccess.open("res://addons/noa_textures/examples")
	var only : Array = Array(args.slice(2))
	for f in dir.get_files():
		if f.get_extension() != "ptex" or (not only.is_empty() and not (f.get_basename() in only)):
			continue
		var g : TextureGraph = TextureGraph.new()
		g.recipe_path = "res://addons/noa_textures/examples/" + f
		g.size_log2 = log2
		g.use_cache = false
		var t0 : int = Time.get_ticks_msec()
		var paths : PackedStringArray = await g.bake_to_files(out.path_join(f.get_basename()))
		print("MEASURE %s generate+write %d ms, files %s" % [f, Time.get_ticks_msec() - t0, ",".join(paths)])
	get_tree().quit()
