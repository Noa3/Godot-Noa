extends SceneTree

# Usage: godot --headless --path <project> --script make_inspector_fixtures.gd
# Makes what the Build Size Inspector test needs: a big smooth texture that the scene uses, a raw texture, a texture
# nothing uses, a WAV, two equal files, and text that compresses well.

func _write(path: String, data: PackedByteArray) -> void:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_buffer(data)
	f.close()

func _init() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	var small := Image.create(256, 128, false, Image.FORMAT_RGBA8)
	for y in 128:
		for x in 256:
			small.set_pixel(x, y, Color(rng.randf(), rng.randf(), rng.randf(), 1.0))
	small.resize(2048, 1024, Image.INTERPOLATE_CUBIC)
	small.save_png("res://tex_big.png")
	var raw := Image.create(512, 512, false, Image.FORMAT_RGBA8)
	for y in 512:
		for x in 512:
			raw.set_pixel(x, y, Color(rng.randf(), 0.5, 0.25, 1.0))
	raw.save_png("res://tex_raw.png")
	raw.save_png("res://tex_unused.png")

	# Two seconds of a tone, 16 bit mono.
	var wav := AudioStreamWAV.new()
	wav.format = AudioStreamWAV.FORMAT_16_BITS
	wav.mix_rate = 44100
	var pcm := PackedByteArray()
	pcm.resize(44100 * 2 * 2)
	for i in 44100 * 2:
		pcm.encode_s16(i * 2, int(sin(i * 0.05) * 12000.0) + rng.randi_range(-2000, 2000))
	wav.data = pcm
	wav.save_to_wav("res://sound.wav")

	var same := PackedByteArray()
	same.resize(20000)
	for i in same.size():
		same[i] = rng.randi() % 256
	_write("res://data/dup_a.bin", same)
	_write("res://data/dup_b.bin", same)
	var text := ""
	for i in 20000:
		text += '{"id": %d, "name": "unit_%d", "pos": [%d, %d]},\n' % [i, i % 211, i % 97, i % 31]
	_write("res://data/large.json", ("[" + text + "{}]").to_utf8_buffer())
	print("FIXTURE: inspector done")
	quit(0)
