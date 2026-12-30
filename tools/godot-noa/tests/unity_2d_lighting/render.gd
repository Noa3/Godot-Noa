extends SceneTree
func _initialize():
	for name in ["Global", "GlobalPoint"]:
		var ps = load("res://Assets/%s.unity" % name)
		if ps == null:
			print("LOAD FAILED ", name)
			continue
		var root = ps.instantiate()
		get_root().add_child(root)
		var cam = Camera2D.new()
		get_root().add_child(cam)
		await process_frame
		await process_frame
		await process_frame
		var img = get_root().get_texture().get_image()
		var c = img.get_pixel(img.get_width() / 2, img.get_height() / 2)
		print("RESULT ", name, " center=", Vector3i(c.r8, c.g8, c.b8), " corner=", Vector3i(img.get_pixel(2, 2).r8, img.get_pixel(2, 2).g8, img.get_pixel(2, 2).b8))
		root.queue_free()
		cam.queue_free()
		await process_frame
	quit()
