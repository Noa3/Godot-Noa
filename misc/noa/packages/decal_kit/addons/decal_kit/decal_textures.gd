@tool
class_name DecalTextures
extends RefCounted
## Decal textures drawn by code, so that the package needs no image files: bullet hole, blood splat,
## scorch mark, footprints, tyre track, puddle, crack, dirt. Every function returns a [DecalVariant] with
## albedo (alpha = coverage), normal map and ORM map. They are examples and a starting point: change the
## numbers, or replace the textures with your own art and keep the styles.
##
## Drawing 128x128 pixels in GDScript takes a few hundredths of a second; a whole set is ready in about a second.
## Same [param seed_value], same picture.

const DEFAULT_SIZE := 128

# One pixel of a texture: set by the drawing callbacks.
class Pixel:
	extends RefCounted
	var alpha := 0.0
	var color := Color.BLACK
	var height := 0.0
	var roughness := 0.8
	var metallic := 0.0
	var occlusion := 1.0


static func bullet_hole(seed_value: int = 1, size: int = 192) -> DecalVariant:
	var noise := _noise(seed_value, 5.0)
	var crack_angles := PackedFloat32Array()
	var crack_lengths := PackedFloat32Array()
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value
	for i in range(6):
		crack_angles.append(rng.randf() * TAU)
		crack_lengths.append(rng.randf_range(0.14, 0.3))
	return _render(size, 1.8, func(uv: Vector2, px: Pixel) -> void:
		var d := uv - Vector2(0.5, 0.5)
		var r := d.length()
		var angle := atan2(d.y, d.x)
		var warp := 1.0 + 0.4 * noise.get_noise_2d(cos(angle) * 3.0, sin(angle) * 3.0)
		var hole := 0.075 * warp
		var chip := 0.2 * warp
		var ring := smoothstep(chip, chip * 0.6, r)
		var crater := smoothstep(hole * 1.2, hole * 0.85, r)
		var cracks := 0.0
		for i in range(crack_angles.size()):
			var delta := absf(wrapf(angle - crack_angles[i], -PI, PI))
			var line := smoothstep(0.045, 0.0, delta * r) * smoothstep(crack_lengths[i], crack_lengths[i] * 0.4, r)
			cracks = maxf(cracks, line)
		px.alpha = clampf(maxf(ring * 0.7, maxf(crater, cracks * 0.55)), 0.0, 1.0)
		px.color = Color(0.04, 0.035, 0.03).lerp(Color(0.3, 0.28, 0.25), clampf((1.0 - crater) * 0.8, 0.0, 1.0))
		px.height = -crater * 1.0 - cracks * 0.25 + ring * 0.2 * (1.0 - crater)
		px.roughness = 0.85
		px.occlusion = 1.0 - crater * 0.9
	)


static func blood_splat(seed_value: int = 1, size: int = 192) -> DecalVariant:
	var noise := _noise(seed_value, 4.0)
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value
	var drops: Array[Vector3] = []
	for i in range(16):
		var a := rng.randf() * TAU
		var dist := rng.randf_range(0.2, 0.46)
		drops.append(Vector3(0.5 + cos(a) * dist, 0.5 + sin(a) * dist, rng.randf_range(0.012, 0.045)))
	return _render(size, 0.9, func(uv: Vector2, px: Pixel) -> void:
		var d := uv - Vector2(0.5, 0.5)
		var r := d.length()
		var shape := 0.24 + 0.1 * noise.get_noise_2d(uv.x * 6.0, uv.y * 6.0)
		var coverage := smoothstep(shape + 0.02, shape - 0.03, r)
		for drop in drops:
			coverage = maxf(coverage, smoothstep(drop.z, drop.z * 0.6, uv.distance_to(Vector2(drop.x, drop.y))))
		var thick := clampf(coverage * (0.6 + 0.4 * noise.get_noise_2d(uv.x * 11.0 + 7.0, uv.y * 11.0)), 0.0, 1.0)
		px.alpha = clampf(coverage * 1.05, 0.0, 1.0)
		px.color = Color(0.42, 0.015, 0.02).lerp(Color(0.12, 0.004, 0.006), thick * 0.7)
		px.height = thick * 0.35
		px.roughness = 0.12
		px.occlusion = 1.0
	)


static func scorch(seed_value: int = 1, size: int = DEFAULT_SIZE) -> DecalVariant:
	var noise := _noise(seed_value, 3.0)
	return _render(size, 0.4, func(uv: Vector2, px: Pixel) -> void:
		var r := (uv - Vector2(0.5, 0.5)).length()
		var edge := 0.38 + 0.12 * noise.get_noise_2d(uv.x * 5.0, uv.y * 5.0)
		var soot := smoothstep(edge, edge * 0.15, r)
		px.alpha = clampf(soot * 0.95, 0.0, 1.0)
		px.color = Color(0.015, 0.014, 0.013)
		px.height = -soot * 0.1
		px.roughness = 0.95
		px.occlusion = 1.0 - soot * 0.3
	)


## A shoe print. [param left] mirrors it. [param ground] changes the look: "dry" (dust), "wet" (dark and glossy), "snow" (pressed, blue-grey).
static func footprint(left: bool = false, ground: StringName = &"dry", size: int = 192) -> DecalVariant:
	var noise := _noise(11, 6.0)
	# Half width of the sole from the toe (top, v = 0.04) to the heel (bottom, v = 0.97).
	var profile: Array[Vector2] = [Vector2(0.04, 0.0), Vector2(0.07, 0.09), Vector2(0.14, 0.165), Vector2(0.3, 0.19), Vector2(0.45, 0.165), Vector2(0.58, 0.115), Vector2(0.68, 0.105), Vector2(0.8, 0.125), Vector2(0.9, 0.115), Vector2(0.96, 0.07), Vector2(0.985, 0.0)]
	return _render(size, 2.6 if ground != &"snow" else 3.4, func(uv: Vector2, px: Pixel) -> void:
		var p := Vector2(1.0 - uv.x if left else uv.x, uv.y)
		var half_width := _profile_at(profile, p.y)
		# The inner side is hollowed at the arch, so the print is not symmetric.
		var center := 0.5 + 0.035 * smoothstep(0.45, 0.62, p.y) * smoothstep(0.85, 0.65, p.y)
		var across := absf(p.x - center)
		var shape := smoothstep(half_width, half_width - 0.03, across) if half_width > 0.0 else 0.0
		# Tread: ribs across the ball of the foot, a block pattern on the heel.
		var ribs := 0.5 + 0.5 * sin(p.y * 95.0)
		var tread := 1.0
		if p.y < 0.55:
			tread = 0.72 + 0.28 * smoothstep(0.3, 0.7, ribs)
		elif p.y > 0.74:
			tread = 0.78 + 0.22 * smoothstep(0.3, 0.7, 0.5 + 0.5 * sin(p.x * 80.0) * sin(p.y * 60.0))
		var grain := 0.85 + 0.15 * noise.get_noise_2d(p.x * 25.0, p.y * 25.0)
		px.alpha = clampf(shape * tread * grain, 0.0, 1.0)
		match ground:
			&"wet":
				px.color = Color(0.05, 0.04, 0.035)
				px.roughness = 0.08
				px.alpha *= 0.85
			&"snow":
				px.color = Color(0.62, 0.7, 0.8)
				px.roughness = 0.9
				px.alpha *= 0.9
			_:
				px.color = Color(0.2, 0.15, 0.1)
				px.roughness = 0.92
				px.alpha *= 0.7
		# A rim of displaced ground around the print, so that it has relief and does not look painted on.
		var outer := smoothstep(half_width + 0.07, half_width + 0.015, across) if half_width > 0.0 else 0.0
		var rim := clampf(outer - shape, 0.0, 1.0)
		px.height = -shape * tread * 1.0 + rim * 0.55
		if ground == &"snow":
			px.alpha = maxf(px.alpha, rim * 0.35)
			px.color = px.color.lerp(Color(0.8, 0.85, 0.92), rim)
		px.occlusion = 1.0 - shape * 0.35
	)


## One piece of a tyre track. The pattern repeats four times along the piece and is the same at both ends, so pieces line up.
static func tyre_track(size: int = DEFAULT_SIZE) -> DecalVariant:
	var noise := _noise(5, 4.0)
	return _render(size, 1.2, func(uv: Vector2, px: Pixel) -> void:
		# The track runs along v (top of the texture = direction of travel).
		var across := absf(uv.x - 0.5)
		var band := smoothstep(0.26, 0.22, across) * smoothstep(0.06, 0.1, across + 0.15)
		var chevron := 0.5 + 0.5 * sin((uv.y * 4.0 + across * 1.6) * TAU * 2.0)
		var tread := smoothstep(0.35, 0.65, chevron)
		var grain := 0.8 + 0.2 * noise.get_noise_2d(uv.x * 30.0, uv.y * 30.0)
		var center_groove := smoothstep(0.0, 0.025, across)
		px.alpha = clampf(band * (0.35 + 0.55 * tread) * grain * center_groove, 0.0, 1.0)
		px.color = Color(0.07, 0.06, 0.055)
		px.height = -tread * band * 0.6
		px.roughness = 0.9
		px.occlusion = 1.0
	)


## The tread of a tyre for a ribbon ([RibbonStyle]): runs along V, covers the whole width (U = 0 is the left edge)
## and is seamless along V, so it can repeat every meter. [param ground]: "rubber" (dark rubber film on
## hard ground), "mud" (deep tread in soft ground, brown), "snow" (pressed snow, blue-grey).
static func tyre_ribbon(ground: StringName = &"rubber", width: int = 128, height: int = 256) -> DecalVariant:
	var noise := _noise(5, 4.0)
	var soft_ground := ground != &"rubber"
	var depth := 1.0 if ground == &"mud" else (0.8 if ground == &"snow" else 0.45)
	return _render_rect(width, height, 2.6 if soft_ground else 1.0, func(uv: Vector2, px: Pixel) -> void:
		var across := absf(uv.x - 0.5) * 2.0
		# Herringbone: 24 grooves per tile, leaning towards the middle. A whole number, so that the tile is seamless.
		var phase := uv.y * 24.0 + across * 6.0
		var groove := smoothstep(0.62, 0.78, 0.5 + 0.5 * sin(phase * TAU))
		# The middle is a closed rib; the shoulders get blocks.
		var rib := smoothstep(0.07, 0.11, across)
		var block := 1.0 - groove * rib
		var shoulder := smoothstep(0.78, 0.9, across)
		block *= 1.0 - shoulder * smoothstep(0.35, 0.5, 0.5 + 0.5 * sin(uv.y * 24.0 * TAU * 0.5))
		# Noise on a cylinder around V, so that it repeats exactly.
		var angle := uv.y * TAU
		var grain := 0.5 + 0.5 * noise.get_noise_3d(uv.x * 40.0, cos(angle) * 6.37, sin(angle) * 6.37)
		var coverage := clampf(0.25 + 0.65 * block, 0.0, 1.0) * (0.78 + 0.22 * grain)
		match ground:
			&"mud":
				px.color = Color(0.25, 0.165, 0.1).lerp(Color(0.15, 0.1, 0.06), grain * 0.7 + (1.0 - block) * 0.2)
				px.alpha = clampf(0.5 + 0.45 * block, 0.0, 1.0) * (0.8 + 0.2 * grain)
				px.roughness = 0.9
			&"snow":
				px.color = Color(0.72, 0.78, 0.87).lerp(Color(0.58, 0.66, 0.78), grain * 0.5 + (1.0 - block) * 0.25)
				px.alpha = clampf(0.45 + 0.5 * block, 0.0, 1.0) * (0.85 + 0.15 * grain)
				px.roughness = 0.75
			_:
				px.color = Color(0.12, 0.115, 0.11)
				px.alpha = coverage
				px.roughness = 0.85
		# Ribs press into the ground, grooves stay high; mud and snow are pressed deeper.
		px.height = (-block * depth) + (0.15 if soft_ground else 0.0) * groove
		px.occlusion = 1.0 - groove * 0.35 * float(soft_ground)
	, true)


## A puddle that fills the low spots of the ground. The outline is cut from a bowl (several lobes that run into each other)
## by an uneven ground made of noise at three scales, so that the edge is ragged and stones and mud stick out of the
## shallow water. The water is clear: the ground shows through it, darker where it is deeper. It is not a mirror by itself:
## it has no metal, only a very smooth surface, so it is nearly clear seen from above and a mirror at a flat angle (the
## renderer's own Fresnel). Around the water the ground is dark and wet over a wide zone, with no bright rim.
## [param elongation] stretches the shape (1 = round); 0 takes it from the seed.
static func puddle(seed_value: int = 1, size: int = 256, lobe_count: int = 0, elongation: float = 0.0) -> DecalVariant:
	var low := _noise(seed_value * 3, 2.5)
	var mid := _noise(seed_value + 50, 7.0)
	var high := _noise(seed_value + 100, 18.0)
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value * 7919
	var lobes := lobe_count if lobe_count > 0 else 1 + (seed_value - 1) % 4
	var stretch := elongation if elongation > 0.0 else rng.randf_range(1.0, 1.9)
	var scale := 1.0 / sqrt(stretch)
	var centers: Array[Vector3] = [Vector3(0.5 + rng.randf_range(-0.03, 0.03), 0.5 + rng.randf_range(-0.03, 0.03), rng.randf_range(0.15, 0.2) * scale)]
	for i in range(1, lobes):
		var a := rng.randf() * TAU
		var dist := rng.randf_range(0.12, 0.21) * scale
		centers.append(Vector3(0.5 + cos(a) * dist, 0.5 + sin(a) * dist, rng.randf_range(0.06, 0.13) * scale))
	var deep_color := Color(0.045, 0.05, 0.05)
	var damp_color := Color(0.035, 0.03, 0.028)
	return _render(size, 0.1, func(uv: Vector2, px: Pixel) -> void:
		# The shape is stretched along x.
		var q := Vector2(0.5 + (uv.x - 0.5) / stretch, uv.y)
		var field := 0.0
		for c in centers:
			field += c.z * c.z / maxf(q.distance_squared_to(Vector2(c.x, c.y)), 1e-5)
		var ground := 0.5 * low.get_noise_2d(uv.x * 8.0, uv.y * 8.0) + 0.3 * mid.get_noise_2d(uv.x * 8.0, uv.y * 8.0) + 0.2 * high.get_noise_2d(uv.x * 8.0, uv.y * 8.0)
		# Depth of the water: the bowl minus the unevenness of the ground, so the edge is cut by stones and clods.
		var bowl := clampf((field - 1.0) * 0.24, 0.0, 1.0)
		var depth := bowl + 0.05 - (0.09 + 0.09 * smoothstep(1.0, 0.0, bowl * 4.0)) * (ground * 0.5 + 0.5) * 1.6 + 0.02
		var water := smoothstep(0.0, 0.07, depth)
		# Wide dark wet zone around and in between.
		var damp_field := field * (1.0 + 0.3 * mid.get_noise_2d(uv.x * 8.0, uv.y * 8.0)) + 0.3 * ground
		var damp := smoothstep(0.1, 0.9, damp_field)
		var shallow := smoothstep(0.0, 0.35, depth)
		var water_alpha := water * lerpf(0.3, 0.78, shallow)
		var damp_alpha := damp * 0.6
		px.alpha = clampf(water_alpha + damp_alpha * (1.0 - water_alpha), 0.0, 1.0)
		px.color = damp_color.lerp(deep_color, water)
		px.height = 0.0
		# Water is very smooth: its own reflection grows with the angle; wet ground is a little glossy.
		px.roughness = lerpf(0.42, 0.03, water)
		px.metallic = 0.0
		px.occlusion = 1.0
	)


static func crack(seed_value: int = 1, size: int = 192) -> DecalVariant:
	var image := Image.create(size, size, false, Image.FORMAT_RGBA8)
	var height := Image.create(size, size, false, Image.FORMAT_R8)
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value
	var center := Vector2(size * 0.5, size * 0.5)
	for branch in range(5):
		_draw_crack(height, rng, center, rng.randf() * TAU, size * 0.46, 2.0, 2, size)
	var dark := Color(0.03, 0.03, 0.03)
	for y in range(size):
		for x in range(size):
			var v := height.get_pixel(x, y).r
			image.set_pixel(x, y, Color(dark.r, dark.g, dark.b, v))
	return _from_images(image, height, 1.8, 0.9)


static func dirt(seed_value: int = 1, size: int = DEFAULT_SIZE) -> DecalVariant:
	var noise := _noise(seed_value, 3.5)
	var fine := _noise(seed_value + 5, 14.0)
	return _render(size, 0.5, func(uv: Vector2, px: Pixel) -> void:
		var r := (uv - Vector2(0.5, 0.5)).length()
		var edge := 0.4 + 0.15 * noise.get_noise_2d(uv.x * 4.0, uv.y * 4.0)
		var cover := smoothstep(edge, edge * 0.3, r)
		var mottled := 0.5 + 0.5 * fine.get_noise_2d(uv.x * 12.0, uv.y * 12.0)
		px.alpha = clampf(cover * (0.35 + 0.5 * mottled), 0.0, 1.0)
		px.color = Color(0.22, 0.16, 0.1).lerp(Color(0.1, 0.08, 0.06), mottled * 0.6)
		px.height = cover * mottled * 0.3
		px.roughness = 1.0
		px.occlusion = 1.0
	)


# --- drawing ----------------------------------------------------------------------------

static func _noise(seed_value: int, frequency: float) -> FastNoiseLite:
	var noise := FastNoiseLite.new()
	noise.seed = seed_value
	noise.noise_type = FastNoiseLite.TYPE_SIMPLEX_SMOOTH
	noise.frequency = 1.0 / frequency * 0.6
	noise.fractal_octaves = 3
	return noise


static func _profile_at(profile: Array[Vector2], v: float) -> float:
	if v <= profile[0].x or v >= profile[profile.size() - 1].x:
		return 0.0
	for i in range(profile.size() - 1):
		var a := profile[i]
		var b := profile[i + 1]
		if v <= b.x:
			return lerpf(a.y, b.y, smoothstep(a.x, b.x, v))
	return 0.0


static func _ellipse(p: Vector2, center: Vector2, radii: Vector2) -> float:
	var d := (p - center) / radii
	return 1.0 - d.length()


# Runs [param shade] over every pixel and builds albedo, normal and ORM from what it sets.
static func _render(size: int, bump_strength: float, shade: Callable) -> DecalVariant:
	return _render_rect(size, size, bump_strength, shade, false)


# The same for a picture of [param width] x [param height]. With [param wrap_v] the normal map is seamless along V.
static func _render_rect(width: int, height: int, bump_strength: float, shade: Callable, wrap_v: bool) -> DecalVariant:
	var albedo := PackedByteArray()
	var orm := PackedByteArray()
	albedo.resize(width * height * 4)
	orm.resize(width * height * 3)
	var heights := PackedFloat32Array()
	heights.resize(width * height)
	var px := Pixel.new()
	for y in range(height):
		for x in range(width):
			px.alpha = 0.0
			px.color = Color.BLACK
			px.height = 0.0
			px.roughness = 0.8
			px.metallic = 0.0
			px.occlusion = 1.0
			shade.call(Vector2((x + 0.5) / width, (y + 0.5) / height), px)
			var i := y * width + x
			albedo[i * 4] = int(clampf(px.color.r, 0.0, 1.0) * 255.0 + 0.5)
			albedo[i * 4 + 1] = int(clampf(px.color.g, 0.0, 1.0) * 255.0 + 0.5)
			albedo[i * 4 + 2] = int(clampf(px.color.b, 0.0, 1.0) * 255.0 + 0.5)
			albedo[i * 4 + 3] = int(clampf(px.alpha, 0.0, 1.0) * 255.0 + 0.5)
			orm[i * 3] = int(clampf(px.occlusion, 0.0, 1.0) * 255.0 + 0.5)
			orm[i * 3 + 1] = int(clampf(px.roughness, 0.0, 1.0) * 255.0 + 0.5)
			orm[i * 3 + 2] = int(clampf(px.metallic, 0.0, 1.0) * 255.0 + 0.5)
			heights[i] = px.height * px.alpha
	var variant := DecalVariant.new()
	variant.albedo = _texture(Image.create_from_data(width, height, false, Image.FORMAT_RGBA8, albedo))
	variant.normal = _texture(_normal_from_height_rect(heights, width, height, bump_strength, wrap_v))
	variant.orm = _texture(Image.create_from_data(width, height, false, Image.FORMAT_RGB8, orm))
	return variant


static func _from_images(color: Image, height: Image, bump_strength: float, roughness: float) -> DecalVariant:
	var size := color.get_width()
	var heights := PackedFloat32Array()
	heights.resize(size * size)
	var orm := PackedByteArray()
	orm.resize(size * size * 3)
	for y in range(size):
		for x in range(size):
			var i := y * size + x
			var h := height.get_pixel(x, y).r
			heights[i] = -h
			orm[i * 3] = int((1.0 - h * 0.6) * 255.0)
			orm[i * 3 + 1] = int(roughness * 255.0)
			orm[i * 3 + 2] = 0
	var variant := DecalVariant.new()
	variant.albedo = _texture(color)
	variant.normal = _texture(_normal_from_height(heights, size, bump_strength))
	variant.orm = _texture(Image.create_from_data(size, size, false, Image.FORMAT_RGB8, orm))
	return variant


static func _normal_from_height(heights: PackedFloat32Array, size: int, strength: float) -> Image:
	return _normal_from_height_rect(heights, size, size, strength, false)


static func _normal_from_height_rect(heights: PackedFloat32Array, width: int, height: int, strength: float, wrap_v: bool) -> Image:
	var packed := _normal_data(heights, width, height, strength, wrap_v)
	var image := Image.create_from_data(width, height, false, Image.FORMAT_RGBA8, packed.to_byte_array())
	image.convert(Image.FORMAT_RGB8)
	return image


## The normal map of a height field as one int per pixel (red, green, blue, 0). OpenGL convention: +X right, +Y toward
## the top of the image. Native code in an export (about 19 times faster), the same result in the script VM.
@native
static func _normal_data(heights: PackedFloat32Array, width: int, height: int, strength: float, wrap_v: bool) -> PackedInt32Array:
	var out := PackedInt32Array()
	out.resize(width * height)
	var scale := maxi(width, height) * 0.02
	for y in range(height):
		var up_y := maxi(y - 1, 0)
		var down_y := mini(y + 1, height - 1)
		if wrap_v:
			up_y = (y - 1 + height) % height
			down_y = (y + 1) % height
		for x in range(width):
			var left := heights[y * width + maxi(x - 1, 0)]
			var right := heights[y * width + mini(x + 1, width - 1)]
			var up := heights[up_y * width + x]
			var down := heights[down_y * width + x]
			var n := Vector3((left - right) * strength * scale, (down - up) * strength * scale, 1.0)
			n = n / sqrt(n.length_squared())
			var r := int((n.x * 0.5 + 0.5) * 255.0 + 0.5)
			var g := int((n.y * 0.5 + 0.5) * 255.0 + 0.5)
			var b := int((n.z * 0.5 + 0.5) * 255.0 + 0.5)
			out[y * width + x] = r + g * 256 + b * 65536
	return out


static func _texture(image: Image) -> ImageTexture:
	image.generate_mipmaps()
	return ImageTexture.create_from_image(image)


# A crack that wanders, thins out and sometimes forks.
static func _draw_crack(image: Image, rng: RandomNumberGenerator, from: Vector2, angle: float, length: float, width: float, forks: int, size: int) -> void:
	var position := from
	var steps := int(length / 0.7)
	for step in range(steps):
		var t := float(step) / steps
		angle += rng.randf_range(-0.1, 0.1)
		position += Vector2(cos(angle), sin(angle)) * 0.7
		var brush := maxf(width * (1.0 - t * 0.8), 0.9)
		_stamp(image, position, brush, size)
		if forks > 0 and rng.randf() < 0.012:
			_draw_crack(image, rng, position, angle + rng.randf_range(-1.0, 1.0), length * (1.0 - t) * 0.7, brush * 0.7, forks - 1, size)


static func _stamp(image: Image, at: Vector2, radius: float, size: int) -> void:
	var r := int(ceil(radius))
	for dy in range(-r, r + 1):
		for dx in range(-r, r + 1):
			var x := int(at.x) + dx
			var y := int(at.y) + dy
			if x < 0 or y < 0 or x >= size or y >= size:
				continue
			var d := Vector2(dx, dy).length()
			if d <= radius:
				var v := clampf(1.0 - d / (radius + 0.5), 0.0, 1.0)
				image.set_pixel(x, y, Color(maxf(image.get_pixel(x, y).r, v), 0, 0, 1))
