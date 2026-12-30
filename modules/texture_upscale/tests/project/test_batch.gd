extends Node
## Run with the editor build (the class does not exist in export templates):
##   godot --headless --path modules/texture_upscale/tests/project res://test_batch.tscn
## Checks the core of the editor's "Upscale Textures" tool.

var failures := 0


func check(ok: bool, what: String) -> void:
	print(("PASS  " if ok else "FAIL  ") + what)
	if not ok:
		failures += 1


func _ready() -> void:
	if not ClassDB.class_exists("TextureUpscaleBatch"):
		print("SKIP  TextureUpscaleBatch only exists in the editor build")
		get_tree().quit(0)
		return
	DirAccess.make_dir_recursive_absolute("user://batch")
	for old in DirAccess.get_files_at("user://batch"):
		DirAccess.remove_absolute("user://batch/" + old)
	var img := Image.create(128, 96, false, Image.FORMAT_RGBA8)
	var rng := RandomNumberGenerator.new()
	rng.seed = 3
	for y in 96:
		for x in 128:
			img.set_pixel(x, y, Color(0.5 + 0.4 * sin(x * 0.2), 0.5 + 0.4 * cos(y * 0.15), 0.4 + rng.randf() * 0.2))
	img.save_png("user://batch/a.png")
	img.save_png("user://batch/b.png")
	var before := FileAccess.get_file_as_bytes("user://batch/a.png")
	FileAccess.open("user://batch/notes.txt", FileAccess.WRITE).store_string("not a picture")

	check(TextureUpscaleBatch.is_supported_file("res://x/Wall.PNG") and not TextureUpscaleBatch.is_supported_file("res://x/a.exr") and not TextureUpscaleBatch.is_supported_file("res://x/a.gd"), "supported file types")

	var batch := TextureUpscaleBatch.new()
	add_child(batch)
	batch.scale = 2
	batch.start(PackedStringArray(["user://batch/a.png", "user://batch/b.png", "user://batch/notes.txt", "user://batch/missing.png"]))
	check(batch.is_running(), "running after start")
	await batch.finished
	check(not batch.is_running() and batch.get_progress() == 1.0, "finished")
	check(batch.get_output_path("user://batch/a.png") == "user://batch/a_x2.png", "output is a_x2.png next to the original")
	var out := Image.load_from_file("user://batch/a_x2.png")
	check(out != null and out.get_width() == 256 and out.get_height() == 192 and not out.has_mipmaps(), "saved picture is 2x without mipmaps")
	check(FileAccess.get_file_as_bytes("user://batch/a.png") == before, "the original is not changed")
	check(batch.get_error("user://batch/notes.txt") != "" and batch.get_error("user://batch/missing.png") != "", "unsupported and missing files are reported")
	check(batch.get_failed_count() == 2 and batch.get_saved_paths().size() == 2, "2 saved, 2 failed")

	# Again: nothing is overwritten.
	batch.scale = 2
	batch.start(PackedStringArray(["user://batch/a.png"]))
	await batch.finished
	check(batch.get_output_path("user://batch/a.png") == "user://batch/a_x2_2.png" and FileAccess.file_exists("user://batch/a_x2.png"), "a second run makes a_x2_2.png")

	# Another factor and kind.
	batch.scale = 4
	batch.kind = TextureUpscaler.KIND_DATA
	batch.start(PackedStringArray(["user://batch/b.png"]))
	await batch.finished
	var out4 := Image.load_from_file(batch.get_output_path("user://batch/b.png"))
	check(out4 != null and out4.get_width() == 512 and batch.get_output_path("user://batch/b.png").ends_with("b_x4.png"), "4x gives b_x4.png at 512 pixels")

	# An empty list still finishes.
	batch.start(PackedStringArray())
	await batch.finished
	check(true, "empty list finishes")

	batch.queue_free()
	print("DONE, failures: ", failures)
	get_tree().quit(1 if failures > 0 else 0)
