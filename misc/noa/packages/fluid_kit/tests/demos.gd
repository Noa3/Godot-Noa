extends SceneTree
## Runs both demo scenes for a while and saves a picture of each: godot --path . -s tests/demos.gd -- out_dir

func _initialize() -> void:
	Engine.max_physics_steps_per_frame = 1
	var out := OS.get_cmdline_user_args()[0] if OS.get_cmdline_user_args().size() > 0 else "/tmp/fl"
	for entry in [["res://addons/fluid_kit/demo/fluid_demo.tscn", "demo3d", 100, 0], ["res://addons/fluid_kit/demo/fluid_demo.tscn", "demo3d_dam", 50, KEY_3], ["res://addons/fluid_kit/demo/fluid_demo_2d.tscn", "demo2d", 150, 0]]:
		var inst: Node = (load(entry[0]) as PackedScene).instantiate()
		root.add_child(inst)
		await process_frame
		if entry[3] != 0:
			var ev := InputEventKey.new()
			ev.keycode = entry[3]
			ev.pressed = true
			inst.call("_unhandled_key_input", ev)
		for f in entry[2]:
			await physics_frame
		await process_frame
		await process_frame
		root.get_viewport().get_texture().get_image().save_png("%s/%s.png" % [out, entry[1]])
		print("saved ", entry[1])
		inst.queue_free()
		await process_frame
		await process_frame
	quit(0)
