extends SceneTree

# Usage: godot --headless --path <project> --script make_compress_fixtures.gd
# Makes files for the compression test: images (so that VRAM-compressed textures exist), text that compresses
# well, random bytes that do not, a tiny file and a stand-in for a video.

func _write(path: String, data: PackedByteArray) -> void:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_buffer(data)
	f.close()

func _init() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for name in ["tex_a", "tex_b"]:
		var img := Image.create(256, 256, false, Image.FORMAT_RGBA8)
		for y in 256:
			for x in 256:
				var v := 0.5 + 0.4 * sin(x * 0.05 + y * 0.03) + rng.randf_range(-0.03, 0.03)
				img.set_pixel(x, y, Color(v, v * 0.8, 1.0 - v, 1.0))
		img.save_png("res://" + name + ".png")

	var text := ""
	for i in 3000:
		text += '{"id": %d, "name": "enemy_%d", "hp": %d},\n' % [i, i % 17, 100 + i % 5]
	_write("res://data/big.json", ("[" + text + "{}]").to_utf8_buffer())
	_write("res://data/tiny.json", "{}".to_utf8_buffer())

	var noise := PackedByteArray()
	noise.resize(100000)
	for i in noise.size():
		noise[i] = rng.randi() % 256
	_write("res://data/random.bin", noise)

	var video := PackedByteArray()
	video.resize(100000) # All zeros: would compress very well, but videos are excluded.
	_write("res://video/clip.ogv", video)
	print("FIXTURE: compress files done")
	quit(0)
