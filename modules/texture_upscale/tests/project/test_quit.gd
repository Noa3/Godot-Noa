extends Node3D
## Quits in the middle of work: the graphics card device of the module must be freed on its own thread and the
## program must end (exit code 0, no hang). Run it with a display and a Vulkan driver (a headless run has no card):
##   godot --rendering-driver vulkan --path modules/texture_upscale/tests/project res://test_quit.tscn -- upscaler
##   godot --rendering-driver vulkan --path modules/texture_upscale/tests/project res://test_quit.tscn -- queue
## The shell checks the exit code and that it does not take more than a few seconds.


func make_big(path: String, seed_value: int) -> void:
	var img := Image.create(1024, 1024, false, Image.FORMAT_RGBA8)
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value
	for y in 1024:
		for x in 1024:
			img.set_pixel(x, y, Color(rng.randf(), rng.randf(), rng.randf()))
	img.save_png(path)


func _ready() -> void:
	var mode := "upscaler"
	var args := OS.get_cmdline_user_args()
	if args.size() > 0:
		mode = args[0]
	print("GPU available: ", TextureUpscaler.is_gpu_available(), ", mode ", mode)
	var paths := PackedStringArray()
	for i in 6:
		var p := "user://quit_%d.png" % i
		if not FileAccess.file_exists(p):
			make_big(p, i)
		paths.append(p)

	if mode == "queue":
		var vp := SubViewport.new()
		vp.size = Vector2i(1152, 648)
		add_child(vp)
		var cam := Camera3D.new()
		vp.add_child(cam)
		cam.position = Vector3(0, 0, 0.3)
		cam.current = true
		for i in paths.size():
			var quad := MeshInstance3D.new()
			var mesh := QuadMesh.new()
			quad.mesh = mesh
			var mat := StandardMaterial3D.new()
			var tex := ImageTexture.create_from_image(Image.load_from_file(paths[i]))
			tex.take_over_path(paths[i])
			mat.albedo_texture = tex
			quad.material_override = mat
			quad.position = Vector3(i * 0.01, 0, 0)
			vp.add_child(quad)
		var queue := TextureUpscaleQueue.new()
		queue.scan_interval = 0.05
		queue.get_upscaler().use_cache = false
		vp.add_child(queue)
		# Wait until the first texture is being made, then quit.
		while queue.get_pending_count() == 0:
			await get_tree().process_frame
		await get_tree().create_timer(0.2).timeout
	else:
		var up := TextureUpscaler.new()
		up.use_cache = false
		up.scale = 2
		add_child(up)
		up.start(paths)
		await get_tree().create_timer(0.1).timeout
	print("QUITTING in the middle of the work")
	get_tree().quit(0)
