extends Node

# Pictures are made by the test script with the same formula.
static func expected(x: int, y: int, grey: bool, alpha: bool) -> Color:
	var v := ((x * 16 + y * 3) % 256) / 255.0
	var a := 1.0
	if alpha:
		a = ((x * 7 + y * 11) % 200 + 40) / 255.0
	if grey:
		return Color(v, v, v, a)
	return Color(v, ((y * 9) % 256) / 255.0, ((x * 5) % 256) / 255.0, a)

func _ready() -> void:
	var names := {
		"grey_rough": [true, false], "grey_alpha": [true, true], "colour_rough": [false, false],
		"grey_excluded": [true, false], "grey_script": [true, false], "grey_srgb": [true, false],
		"grey_node": [true, false],
	}
	var path_of := func(n: String) -> String: return "res://" + n + ".png"
	for n in names:
		var tex: Texture2D = load(path_of.call(n))
		var img := tex.get_image()
		var fmt := img.get_format()
		var levels := img.get_mipmap_count() + 1
		var same := true
		var base := img.duplicate()
		base.clear_mipmaps()
		if base.is_compressed():
			base.decompress()
		base.convert(Image.FORMAT_RGBA8)
		for y in base.get_height():
			for x in base.get_width():
				var want: Color = expected(x, y, names[n][0], names[n][1])
				var got: Color = base.get_pixel(x, y)
				if absf(want.r - got.r) > 0.003 or absf(want.g - got.g) > 0.003 or absf(want.b - got.b) > 0.003 or absf(want.a - got.a) > 0.003:
					same = false
		print("RESULT %s format=%d levels=%d pixels=%s size=%dx%d" % [n, fmt, levels, "same" if same else "DIFFERENT", tex.get_width(), tex.get_height()])
	get_tree().quit()
