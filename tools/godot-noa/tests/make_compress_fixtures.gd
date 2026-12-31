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
	# tex_a: flat bands, which still compress after the GPU texture compression. tex_b: random noise in VRAM mode
	# (whether that shrinks depends on the GPU compressor). tex_c: random noise saved as lossy WebP inside the
	# texture file, which never shrinks.
	var flat := Image.create(256, 256, false, Image.FORMAT_RGBA8)
	for y in 256:
		for x in 256:
			var band := (x / 64 + y / 64) % 4
			flat.set_pixel(x, y, Color(0.2 + band * 0.2, 0.9 - band * 0.2, 0.3, 1.0))
	flat.save_png("res://tex_a.png")
	var noisy := Image.create(256, 256, false, Image.FORMAT_RGBA8)
	for y in 256:
		for x in 256:
			noisy.set_pixel(x, y, Color(rng.randf(), rng.randf(), rng.randf(), 1.0))
	noisy.save_png("res://tex_b.png")
	noisy.save_png("res://tex_c.png")
	# tex_d: big flat bands with some alpha (a block-compressed format of 16 bytes per block), 2 MiB and more with mip levels,
	# so that it is stored in chunks that follow the mip levels.
	# Smooth random blotches (like a photo scaled up) with flat bands on top; the transform has something to gain there.
	var small := Image.create(256, 128, false, Image.FORMAT_RGBA8)
	var rng_d := RandomNumberGenerator.new()
	rng_d.seed = 11
	for y in 128:
		for x in 256:
			small.set_pixel(x, y, Color(rng_d.randf(), rng_d.randf(), rng_d.randf(), 0.5 + rng_d.randf() * 0.5))
	small.resize(2048, 1024, Image.INTERPOLATE_CUBIC)
	var big := small
	for by in 16:
		for bx in 32:
			var band := (bx + by) % 4
			if band == 0:
				big.fill_rect(Rect2i(bx * 64, by * 64, 64, 64), Color(0.2, 0.9, 0.3, 0.5))
	big.save_png("res://tex_d.png")

	var text := ""
	for i in 3000:
		text += '{"id": %d, "name": "enemy_%d", "hp": %d},\n' % [i, i % 17, 100 + i % 5]
	_write("res://data/big.json", ("[" + text + "{}]").to_utf8_buffer())
	_write("res://data/tiny.json", "{}".to_utf8_buffer())
	# Over 1 MiB, so that it is stored in chunks of 256 KiB; the text repeats, so that it compresses well.
	var large := ""
	for i in 60000:
		large += '{"id": %d, "name": "unit_%d", "pos": [%d, %d, %d]},\n' % [i, i % 211, i % 97, i % 31, i % 7]
	_write("res://data/large.json", ("[" + large + "{}]").to_utf8_buffer())

	var noise := PackedByteArray()
	noise.resize(100000)
	for i in noise.size():
		noise[i] = rng.randi() % 256
	_write("res://data/random.bin", noise)

	# 512 KiB of noise three times in a row: in chunks of 256 KiB nothing repeats, as one block it shrinks to a third.
	var block := PackedByteArray()
	block.resize(512 * 1024)
	for i in block.size():
		block[i] = rng.randi() % 256
	var repeated := PackedByteArray()
	for i in 3:
		repeated.append_array(block)
	_write("res://data/repeat.bin", repeated)

	# Many small text-like files of the kinds that share blocks (method 5): config-like json, scripts, scene-like text.
	for i in 90:
		var part := '{\n\t"id": %d,\n\t"kind": "pickup",\n\t"name": "item_%d",\n\t"stats": {"weight": %d, "value": %d},\n\t"tags": ["loot", "world", "tier_%d"]\n}\n' % [i, i, i % 9, 10 + i % 40, i % 5]
		_write("res://small/item_%d.json" % i, (part + part.replace("pickup", "weapon")).to_utf8_buffer())
	for i in 40:
		var code := "extends Node\n\nvar speed := %d\n\nfunc _ready() -> void:\n\tprint(\"ready %d\")\n\nfunc _process(delta: float) -> void:\n\tposition.x += speed * delta\n" % [i, i]
		_write("res://small/script_%d.gd" % i, (code + code.replace("_process", "_physics_process")).to_utf8_buffer())
	for i in 20:
		_write("res://small/scene_%d.tscn" % i, ('[gd_scene format=3]\n\n[node name="Root%d" type="Node2D"]\n\n[node name="Child" type="Sprite2D" parent="."]\nposition = Vector2(%d, %d)\n' % [i, i * 3, i * 7]).to_utf8_buffer())

	var video := PackedByteArray()
	video.resize(100000) # All zeros: would compress very well, but videos are excluded.
	_write("res://video/clip.ogv", video)
	print("FIXTURE: compress files done")
	quit(0)
