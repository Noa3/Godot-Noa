extends SceneTree
# Writes res://atlas.png (noise, 4x4 blocks) so the benchmark has a real imported texture.
# Run once: godot --headless --path . -s make_atlas.gd -- [atlas=2048], then godot --headless --path . --import

func _init() -> void:
	var size := 2048
	for a in OS.get_cmdline_user_args():
		if a.begins_with("atlas="):
			size = int(a.get_slice("=", 1))
	var img := Image.create(size, size, false, Image.FORMAT_RGBA8)
	var rng := RandomNumberGenerator.new()
	rng.seed = 3
	for y in range(0, size, 4):
		for x in range(0, size, 4):
			img.fill_rect(Rect2i(x, y, 4, 4), Color(rng.randf(), rng.randf(), rng.randf(), 1.0))
	img.save_png("res://atlas.png")
	quit()
