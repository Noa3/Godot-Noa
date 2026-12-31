extends SceneTree
## Picture of the demo: xvfb-run -a godot --rendering-driver vulkan --path . -s tests/shot.gd -- out.png

func _initialize() -> void:
	var demo := Node3D.new()
	demo.set_script(load("res://addons/strand_kit/demo/strand_demo.gd"))
	root.add_child(demo)
	for i in 150:
		await process_frame
	var out := "/tmp/strand_demo.png"
	for a in OS.get_cmdline_user_args():
		out = a
	root.get_texture().get_image().save_png(out)
	quit()
