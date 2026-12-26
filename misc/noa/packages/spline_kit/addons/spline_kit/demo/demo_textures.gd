class_name DemoTextures
extends RefCounted
## Textures for the demo, drawn by code from noise (no image files, nothing from a third party).

static func noise(size: Vector2i, seed_value: int, frequency: float, octaves := 4, kind := FastNoiseLite.TYPE_SIMPLEX_SMOOTH) -> Image:
	var n := FastNoiseLite.new()
	n.seed = seed_value
	n.noise_type = kind
	n.frequency = frequency
	n.fractal_type = FastNoiseLite.FRACTAL_FBM
	n.fractal_octaves = octaves
	return n.get_seamless_image(size.x, size.y, false, false, 0.1, true)


static func _lut(gradient: Gradient) -> PackedColorArray:
	var lut := PackedColorArray()
	for i in 256:
		lut.push_back(gradient.sample(float(i) / 255.0))
	return lut


## Colors a gray noise image with a gradient.
static func colorize(gray: Image, gradient: Gradient) -> Image:
	var lut := _lut(gradient)
	var src := gray.get_data()
	var out := PackedByteArray()
	out.resize(src.size() * 3)
	for i in src.size():
		var c := lut[src[i]]
		out[i * 3] = int(c.r * 255.0)
		out[i * 3 + 1] = int(c.g * 255.0)
		out[i * 3 + 2] = int(c.b * 255.0)
	return Image.create_from_data(gray.get_width(), gray.get_height(), false, Image.FORMAT_RGB8, out)


static func _gradient(colors: Array, positions: Array) -> Gradient:
	var g := Gradient.new()
	g.offsets = PackedFloat32Array(positions)
	g.colors = PackedColorArray(colors)
	return g


static func _normal_from(height_image: Image, strength: float) -> Image:
	var img := height_image.duplicate() as Image
	img.convert(Image.FORMAT_RGB8)
	img.bump_map_to_normal_map(strength)
	return img


static func _tex(img: Image, mipmaps := true) -> ImageTexture:
	if mipmaps:
		img.generate_mipmaps()
	return ImageTexture.create_from_image(img)


static func grass() -> ImageTexture:
	var a := noise(Vector2i(256, 256), 11, 0.03, 5)
	var b := noise(Vector2i(256, 256), 12, 0.2, 2)
	var data := a.get_data()
	var fine := b.get_data()
	for i in data.size():
		data[i] = clampi(int(data[i]) * 0.7 + int(fine[i]) * 0.5, 0, 255)
	var mixed := Image.create_from_data(256, 256, false, Image.FORMAT_L8, data)
	return _tex(colorize(mixed, _gradient([Color(0.11, 0.22, 0.06), Color(0.2, 0.36, 0.1), Color(0.36, 0.48, 0.16)], [0.0, 0.55, 1.0])))


static func dirt() -> ImageTexture:
	var a := noise(Vector2i(256, 256), 21, 0.04, 5)
	var b := noise(Vector2i(256, 256), 22, 0.35, 2)
	var data := a.get_data()
	var fine := b.get_data()
	for i in data.size():
		data[i] = clampi(int(data[i]) * 0.65 + int(fine[i]) * 0.55, 0, 255)
	var mixed := Image.create_from_data(256, 256, false, Image.FORMAT_L8, data)
	return _tex(colorize(mixed, _gradient([Color(0.22, 0.17, 0.09), Color(0.38, 0.31, 0.17), Color(0.55, 0.48, 0.3)], [0.0, 0.5, 1.0])))


static func rock() -> ImageTexture:
	var a := noise(Vector2i(256, 256), 31, 0.025, 5, FastNoiseLite.TYPE_CELLULAR)
	var b := noise(Vector2i(256, 256), 32, 0.12, 4)
	var data := a.get_data()
	var fine := b.get_data()
	for i in data.size():
		data[i] = clampi(int(data[i]) * 0.5 + int(fine[i]) * 0.6, 0, 255)
	var mixed := Image.create_from_data(256, 256, false, Image.FORMAT_L8, data)
	return _tex(colorize(mixed, _gradient([Color(0.2, 0.2, 0.21), Color(0.43, 0.41, 0.38), Color(0.62, 0.6, 0.56)], [0.0, 0.5, 1.0])))


## Concrete for curbs and posts.
static func concrete() -> Dictionary:
	var a := noise(Vector2i(256, 256), 41, 0.05, 5)
	var b := noise(Vector2i(256, 256), 42, 0.5, 2)
	var data := a.get_data()
	var fine := b.get_data()
	for i in data.size():
		data[i] = clampi(int(data[i]) * 0.6 + int(fine[i]) * 0.5, 0, 255)
	var mixed := Image.create_from_data(256, 256, false, Image.FORMAT_L8, data)
	return {
		"albedo": _tex(colorize(mixed, _gradient([Color(0.5, 0.5, 0.49), Color(0.68, 0.67, 0.64), Color(0.8, 0.79, 0.75)], [0.0, 0.5, 1.0]))),
		"normal": _tex(_normal_from(mixed, 4.0)),
	}


## Weathered boards. The grain runs along x (along the curve).
static func wood() -> Dictionary:
	var w := 256
	var h := 256
	var base := noise(Vector2i(w, h), 51, 0.02, 3)
	var grain := FastNoiseLite.new()
	grain.seed = 52
	grain.frequency = 0.8
	grain.fractal_octaves = 2
	var bytes := PackedByteArray()
	bytes.resize(w * h)
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	var base_data := base.get_data()
	for y in h:
		# long streaks: noise that varies fast across and slowly along
		for x in w:
			var g := grain.get_noise_2d(x * 0.05, y * 1.0) * 0.5 + 0.5
			bytes[y * w + x] = clampi(int(g * 150.0 + base_data[y * w + x] * 0.45), 0, 255)
	var mixed := Image.create_from_data(w, h, false, Image.FORMAT_L8, bytes)
	return {
		"albedo": _tex(colorize(mixed, _gradient([Color(0.2, 0.15, 0.1), Color(0.42, 0.31, 0.2), Color(0.62, 0.5, 0.36)], [0.0, 0.5, 1.0]))),
		"normal": _tex(_normal_from(mixed, 5.0)),
	}


## Worn asphalt with markings. x runs along the road (8 m), y across the driving surface (6 m).
static func asphalt() -> Dictionary:
	var w := 512
	var h := 256
	var coarse := noise(Vector2i(w, h), 61, 0.012, 4).get_data()
	var mid := noise(Vector2i(w, h), 62, 0.08, 3).get_data()
	var cracks_img := noise(Vector2i(w, h), 63, 0.03, 4, FastNoiseLite.TYPE_CELLULAR)
	var cracks := cracks_img.get_data()
	var wear := noise(Vector2i(w, h), 64, 0.05, 3).get_data()
	var rng := RandomNumberGenerator.new()
	rng.seed = 6
	var albedo := PackedByteArray()
	albedo.resize(w * h * 3)
	var height_data := PackedByteArray()
	height_data.resize(w * h)
	var rough := PackedByteArray()
	rough.resize(w * h)
	for y in h:
		var v := float(y) / float(h)
		# the lanes' wheel tracks are darker and polished, the middle and the sides keep the coarse grain
		var lane := exp(-pow((v - 0.27) / 0.07, 2.0)) + exp(-pow((v - 0.73) / 0.07, 2.0))
		for x in w:
			var i := y * w + x
			var u := float(x) / float(w)
			var base := 0.24 + float(coarse[i]) / 255.0 * 0.08 + float(mid[i]) / 255.0 * 0.05
			base += (rng.randf() - 0.5) * 0.05
			var grain := rng.randf()
			var tone := base * (1.0 - 0.18 * lane)
			var rough_value := 0.88 - 0.22 * lane
			# edge lines at the sides, dashed center line (v = 0.5), both worn by noise
			var paint := 0.0
			if v < 0.05 or v > 0.95:
				paint = 1.0
			elif absf(v - 0.5) < 0.014 and (u < 0.32 or (u > 0.5 and u < 0.82)):
				paint = 1.0
			if paint > 0.0:
				var worn := float(wear[i]) / 255.0
				var keep := clampf((worn - 0.22) * 4.0, 0.0, 1.0)
				keep *= clampf(1.0 - lane * 0.6, 0.0, 1.0)
				# chipped speckles
				if grain > 0.82:
					keep *= 0.4
				tone = lerpf(tone, 0.86, keep * 0.9)
				rough_value = lerpf(rough_value, 0.55, keep)
			# cracks
			var c := float(cracks[i]) / 255.0
			var crack := clampf((0.1 - absf(c - 0.5)) * 12.0, 0.0, 1.0) * clampf((float(wear[i]) / 255.0 - 0.45) * 5.0, 0.0, 1.0)
			tone *= 1.0 - crack * 0.6
			var shade := clampi(int(tone * 255.0), 0, 255)
			albedo[i * 3] = shade
			albedo[i * 3 + 1] = clampi(shade + 1, 0, 255)
			albedo[i * 3 + 2] = clampi(shade + 3, 0, 255)
			height_data[i] = clampi(int((0.5 + (grain - 0.5) * 0.35 + float(mid[i]) / 255.0 * 0.2 - crack * 0.5 - paint * 0.05) * 255.0), 0, 255)
			rough[i] = clampi(int(rough_value * 255.0), 0, 255)
	var albedo_img := Image.create_from_data(w, h, false, Image.FORMAT_RGB8, albedo)
	var height_img := Image.create_from_data(w, h, false, Image.FORMAT_L8, height_data)
	var rough_img := Image.create_from_data(w, h, false, Image.FORMAT_L8, rough)
	return {"albedo": _tex(albedo_img), "normal": _tex(_normal_from(height_img, 3.0)), "roughness": _tex(rough_img)}


static func water_normal(seed_value: int, frequency: float) -> ImageTexture:
	var height := noise(Vector2i(256, 256), seed_value, frequency, 4, FastNoiseLite.TYPE_PERLIN)
	return _tex(_normal_from(height, 6.0))


static func foam() -> ImageTexture:
	return _tex(noise(Vector2i(256, 256), 71, 0.05, 4, FastNoiseLite.TYPE_CELLULAR), true)
