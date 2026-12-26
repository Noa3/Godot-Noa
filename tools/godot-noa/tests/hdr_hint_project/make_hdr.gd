extends SceneTree

# Writes a noisy HDR picture (RGBF, 1200 x 800 = 11 MB raw) as an .exr, which imports as an uncompressed HDR texture.
func _init() -> void:
	var noise := FastNoiseLite.new()
	noise.frequency = 0.05
	var img := Image.create(1200, 800, false, Image.FORMAT_RGBF)
	for y in 800:
		for x in 1200:
			var v := 0.5 + 4.0 * absf(noise.get_noise_2d(x, y))
			img.set_pixel(x, y, Color(v, v * 0.8, v * 0.5))
	var err := img.save_exr("res://sky.exr")
	print("FIXTURE: hdr done err=", err)
	quit()
