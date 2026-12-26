extends SceneTree

# Usage: godot --headless --path <project> --script make_scale_fixtures.gd
# Makes the pictures for the "Lower Texture Resolution" test. The test then sets how each one is imported.

func _pattern(w: int, h: int, seed_value: int) -> Image:
	# Noise (made natively, so it is quick): a picture that does not compress to a few bytes, like a photo or a painted texture.
	var noise := FastNoiseLite.new()
	noise.seed = seed_value
	noise.frequency = 0.2
	noise.fractal_octaves = 4
	var img := noise.get_image(w, h, false, false, false)
	img.convert(Image.FORMAT_RGBA8)
	return img

func _normal_map(w: int, h: int) -> Image:
	var img := Image.create(w, h, false, Image.FORMAT_RGBA8)
	for y in h:
		for x in w:
			var n := Vector3(sin(x * 0.4) * 0.6, cos(y * 0.3) * 0.6, 1.0).normalized()
			img.set_pixel(x, y, Color(n.x * 0.5 + 0.5, n.y * 0.5 + 0.5, n.z * 0.5 + 0.5, 1.0))
	return img

func _init() -> void:
	DirAccess.make_dir_recursive_absolute("res://folder")
	_pattern(1024, 512, 1).save_png("res://vram_mips.png") # VRAM compressed with mipmaps: levels are cut out.
	_pattern(1024, 1024, 2).save_png("res://lossless_mips.png") # Lossless with mipmaps: stored levels are cut out.
	_pattern(1024, 1024, 3).save_png("res://flat_2d.png") # Lossless without mipmaps: decoded and made smaller.
	_normal_map(1024, 1024).save_png("res://normal_2d.png") # Same, but a normal map.
	_pattern(128, 128, 4).save_png("res://small.png") # Below the minimum size.
	_pattern(1024, 1024, 5).save_png("res://keep_me.png") # Keep Original in the import settings.
	_pattern(1024, 1024, 6).save_png("res://force_eighth.png") # Eighth in the import settings.
	_pattern(1024, 1024, 7).save_png("res://folder/excluded.png") # Matches the exclude list.
	print("FIXTURE: texture scale done")
	quit(0)
