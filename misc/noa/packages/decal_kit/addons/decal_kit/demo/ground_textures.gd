extends RefCounted
## Ground materials for the demos, drawn by code (no image files): asphalt, mud and snow with fine detail,
## seamless, 512 x 512 pixels for 3 meters. Meant for judging tracks and puddles up close.

const SIZE := 512
const TILE_METERS := 3.0


static func material(kind: StringName) -> StandardMaterial3D:
	var colors := PackedByteArray()
	colors.resize(SIZE * SIZE * 3)
	var rough := PackedByteArray()
	rough.resize(SIZE * SIZE)
	var heights := Image.create(SIZE, SIZE, false, Image.FORMAT_L8)
	var fine := _noise(1, 0.42, 2).get_seamless_image(SIZE, SIZE, false)
	var mid := _noise(2, 0.045, 4).get_seamless_image(SIZE, SIZE, false)
	var large := _noise(3, 0.012, 3).get_seamless_image(SIZE, SIZE, false)
	var grit := _noise(4, 0.9, 1).get_seamless_image(SIZE, SIZE, false)
	for y in range(SIZE):
		for x in range(SIZE):
			var f := fine.get_pixel(x, y).r
			var m := mid.get_pixel(x, y).r
			var l := large.get_pixel(x, y).r
			var g := grit.get_pixel(x, y).r
			var color := Color.WHITE
			var height := 0.5
			var roughness := 0.9
			match kind:
				&"asphalt":
					var speck := smoothstep(0.62, 0.8, g)
					var dark := smoothstep(0.35, 0.18, g)
					var base := 0.27 + (m - 0.5) * 0.12 + (l - 0.5) * 0.08 + (f - 0.5) * 0.1
					base += speck * 0.22 - dark * 0.07
					color = Color(base, base * 0.99, base * 0.97)
					height = 0.35 + f * 0.35 + speck * 0.25
					roughness = 0.82 - speck * 0.1
				&"mud":
					var clump := smoothstep(0.3, 0.7, m)
					var wet := smoothstep(0.52, 0.62, l)
					var base := Color(0.33, 0.235, 0.15).lerp(Color(0.22, 0.15, 0.095), clump)
					base = base.lerp(Color(0.15, 0.1, 0.065), wet * 0.6)
					var pebble := smoothstep(0.74, 0.86, g)
					color = base * (0.85 + 0.3 * f) + Color(0.2, 0.18, 0.15) * pebble * 0.35
					height = 0.3 + clump * 0.4 + f * 0.2 + pebble * 0.2
					roughness = lerpf(0.85, 0.55, wet)
				_:
					var drift := smoothstep(0.35, 0.65, m)
					var sparkle := smoothstep(0.8, 0.95, g)
					var base := Color(0.8, 0.85, 0.92).lerp(Color(0.95, 0.96, 0.98), drift)
					color = base * (0.94 + 0.06 * f) + Color(0.1, 0.1, 0.1) * sparkle
					height = 0.4 + m * 0.4 + f * 0.1
					roughness = 0.7 - sparkle * 0.3
			var i := y * SIZE + x
			colors[i * 3] = int(clampf(color.r, 0.0, 1.0) * 255.0)
			colors[i * 3 + 1] = int(clampf(color.g, 0.0, 1.0) * 255.0)
			colors[i * 3 + 2] = int(clampf(color.b, 0.0, 1.0) * 255.0)
			rough[i] = int(clampf(roughness, 0.0, 1.0) * 255.0)
			heights.set_pixel(x, y, Color(height, height, height))
	var albedo := Image.create_from_data(SIZE, SIZE, false, Image.FORMAT_RGB8, colors)
	albedo.generate_mipmaps()
	var normal := heights.duplicate() as Image
	normal.convert(Image.FORMAT_RGB8)
	normal.bump_map_to_normal_map(3.5 if kind != &"snow" else 1.5)
	normal.generate_mipmaps()
	var roughness_image := Image.create_from_data(SIZE, SIZE, false, Image.FORMAT_L8, rough)
	roughness_image.generate_mipmaps()
	var result := StandardMaterial3D.new()
	result.albedo_texture = ImageTexture.create_from_image(albedo)
	result.normal_enabled = true
	result.normal_texture = ImageTexture.create_from_image(normal)
	result.roughness_texture = ImageTexture.create_from_image(roughness_image)
	result.roughness_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_RED
	result.roughness = 1.0
	result.texture_filter = BaseMaterial3D.TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC
	result.uv1_scale = Vector3.ONE
	return result


static func _noise(seed_value: int, frequency: float, octaves: int) -> FastNoiseLite:
	var noise := FastNoiseLite.new()
	noise.seed = seed_value
	noise.noise_type = FastNoiseLite.TYPE_SIMPLEX_SMOOTH
	noise.frequency = frequency
	noise.fractal_octaves = octaves
	return noise
