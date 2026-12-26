extends SceneTree
func _init():
	var rng := RandomNumberGenerator.new()
	rng.seed = 1
	for n in ["albedo", "normal", "rough"]:
		var img := Image.create(1024, 1024, false, Image.FORMAT_RGB8)
		for y in 1024:
			for x in 1024:
				img.set_pixel(x, y, Color(rng.randf(), rng.randf() * 0.5 + x / 2048.0, y / 1024.0))
		img.save_png("res://tex_%s.png" % n)
	# heightmap used as data by scripts
	var hm := Image.create(256, 256, false, Image.FORMAT_L8)
	for y in 256:
		for x in 256:
			hm.set_pixel(x, y, Color.from_hsv(0, 0, (sin(x * 0.1) + cos(y * 0.1)) * 0.25 + 0.5))
	hm.save_png("res://heightmap.png")
	# audio: 5 s of noise at 44.1 kHz stereo 16 bit WAV
	var f := FileAccess.open("res://music.wav", FileAccess.WRITE)
	var samples := 44100 * 5
	f.store_buffer("RIFF".to_ascii_buffer()); f.store_32(36 + samples * 4); f.store_buffer("WAVEfmt ".to_ascii_buffer())
	f.store_32(16); f.store_16(1); f.store_16(2); f.store_32(44100); f.store_32(44100 * 4); f.store_16(4); f.store_16(16)
	f.store_buffer("data".to_ascii_buffer()); f.store_32(samples * 4)
	for i in samples * 2:
		f.store_16(rng.randi_range(-12000, 12000) & 0xffff)
	f.close()
	# big visible mesh and its collision shape
	var sphere := SphereMesh.new(); sphere.radius = 2.0; sphere.height = 4.0; sphere.radial_segments = 300; sphere.rings = 150
	var arr := sphere.get_mesh_arrays()
	var am := ArrayMesh.new(); am.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr)
	ResourceSaver.save(am, "res://big_mesh.res")
	var shape := am.create_trimesh_shape()
	ResourceSaver.save(shape, "res://big_shape.res")
	quit()
