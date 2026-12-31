class_name ProceduralLayers
extends RefCounted
## Twelve ground layers made from noise, in a second and without downloads: a start for tests and prototypes, and the
## demo's textures. They are tileable, 256 px by default, and look like what they are called (soft meadow, pebbles,
## scored rock, ...), not like photographs. For photo quality build the arrays from the CC0 scans
## (tools/build_layer_arrays.py) and load them with [method TerrainLayerSet.from_strips].
##
## Each row: base colour A, base colour B (sRGB), height noise kind (0 soft, 1 cells = stones, 2 scored), noise
## frequency, height contrast, roughness, normal strength.
const SPECS := [
	[Color("5c7a2e"), Color("3e5a1c"), 0, 18.0, 0.55, 0.9, 1.5],     # 0 meadow
	[Color("6b5230"), Color("43331c"), 0, 9.0, 0.7, 0.92, 2.5],      # 1 forest floor
	[Color("6a5640"), Color("4a3b2a"), 0, 6.0, 0.5, 0.95, 2.0],      # 2 path
	[Color("8d8678"), Color("57534b"), 1, 7.0, 0.95, 0.85, 4.0],     # 3 gravel
	[Color("6b6b60"), Color("464a3e"), 2, 5.0, 0.9, 0.88, 4.5],      # 4 rock
	[Color("8a877f"), Color("5e5b55"), 1, 4.0, 1.0, 0.9, 5.0],       # 5 scree
	[Color("eef2f5"), Color("cfd8e0"), 0, 4.0, 0.25, 0.55, 0.8],     # 6 snow
	[Color("4e4437"), Color("372f26"), 0, 12.0, 0.6, 0.95, 2.0],     # 7 trodden
	[Color("aeaba0"), Color("77746b"), 2, 3.0, 1.0, 0.8, 5.0],       # 8 limestone
	[Color("73833e"), Color("4d5e2a"), 0, 22.0, 0.55, 0.88, 1.8],    # 9 alpine turf
	[Color("6e5636"), Color("41311d"), 2, 16.0, 0.6, 0.92, 2.0],     # 10 needles
	[Color("3f6a2a"), Color("27481a"), 0, 28.0, 0.7, 0.9, 2.5],      # 11 moss
]


static func make(size := 256, layer_seed := 1) -> TerrainLayerSet:
	var albedos: Array[Image] = []
	var normals: Array[Image] = []
	for i in SPECS.size():
		var spec: Array = SPECS[i]
		var height := _height_image(size, int(spec[2]), float(spec[3]), layer_seed * 101 + i * 13)
		var tint := _noise_image(size, 0.55 * float(spec[3]) / 6.0 + 1.0, layer_seed * 211 + i * 7, FastNoiseLite.TYPE_SIMPLEX_SMOOTH)
		var albedo := Image.create(size, size, false, Image.FORMAT_RGBA8)
		var bump := Image.create(size, size, false, Image.FORMAT_L8)
		var c_a := (spec[0] as Color).srgb_to_linear()
		var c_b := (spec[1] as Color).srgb_to_linear()
		var contrast := float(spec[4])
		for y in size:
			for x in size:
				var h := height.get_pixel(x, y).r
				var t := tint.get_pixel(x, y).r
				var c := c_a.lerp(c_b, clampf(t * 1.2 - 0.1, 0.0, 1.0))
				c = c * (1.0 - 0.5 * contrast + h * contrast)
				var out := c.linear_to_srgb()
				albedo.set_pixel(x, y, Color(out.r, out.g, out.b, h))
				bump.set_pixel(x, y, Color(h, h, h))
		bump.bump_map_to_normal_map(float(spec[6]))
		var normal := Image.create(size, size, false, Image.FORMAT_RGBA8)
		for y in size:
			for x in size:
				var n := bump.get_pixel(x, y)
				normal.set_pixel(x, y, Color(n.r, n.g, n.b, float(spec[5])))
		albedos.append(albedo)
		normals.append(normal)
	return TerrainLayerSet.from_images(albedos, normals)


static func _noise_image(size: int, frequency: float, noise_seed: int, kind: int) -> Image:
	var noise := FastNoiseLite.new()
	noise.noise_type = kind
	noise.seed = noise_seed
	noise.frequency = frequency / size
	noise.fractal_type = FastNoiseLite.FRACTAL_FBM
	noise.fractal_octaves = 4
	var image := noise.get_seamless_image(size, size, false, false, 0.15, true)
	image.convert(Image.FORMAT_RF)
	return image


static func _height_image(size: int, kind: int, frequency: float, noise_seed: int) -> Image:
	var noise := FastNoiseLite.new()
	noise.seed = noise_seed
	noise.frequency = frequency / size
	match kind:
		1:
			noise.noise_type = FastNoiseLite.TYPE_CELLULAR
			noise.cellular_return_type = FastNoiseLite.RETURN_DISTANCE
			noise.fractal_type = FastNoiseLite.FRACTAL_NONE
		2:
			noise.noise_type = FastNoiseLite.TYPE_SIMPLEX_SMOOTH
			noise.fractal_type = FastNoiseLite.FRACTAL_RIDGED
			noise.fractal_octaves = 4
		_:
			noise.noise_type = FastNoiseLite.TYPE_SIMPLEX_SMOOTH
			noise.fractal_type = FastNoiseLite.FRACTAL_FBM
			noise.fractal_octaves = 5
	var image := noise.get_seamless_image(size, size, kind == 1, false, 0.15, true)
	image.convert(Image.FORMAT_RF)
	return image
