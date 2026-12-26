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
	return _render(size, 1.4 if ground != &"snow" else 2.6, func(uv: Vector2, px: Pixel) -> void:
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
		px.height = -shape * tread * 0.8
		px.occlusion = 1.0 - shape * 0.2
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


static func puddle(seed_value: int = 1, size: int = 192) -> DecalVariant:
	var noise := _noise(seed_value, 3.0)
	var detail := _noise(seed_value + 100, 9.0)
	return _render(size, 0.35, func(uv: Vector2, px: Pixel) -> void:
		var d := uv - Vector2(0.5, 0.5)
		var r := d.length()
		var angle := atan2(d.y, d.x)
		var radius := 0.36 + 0.09 * noise.get_noise_2d(cos(angle) * 2.5, sin(angle) * 2.5) + 0.03 * detail.get_noise_2d(cos(angle) * 6.0, sin(angle) * 6.0)
		var water := smoothstep(radius, radius - 0.035, r)
		var depth := smoothstep(radius, 0.0, r)
		px.alpha = clampf(water * 0.9, 0.0, 1.0)
		px.color = Color(0.035, 0.04, 0.045).lerp(Color(0.015, 0.02, 0.025), depth)
		# Quiet rings: rain drops falling in.
		px.height = water * 0.05 * sin(r * 70.0) * (1.0 - r * 1.5)
		px.roughness = 0.02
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
	var albedo := PackedByteArray()
	var orm := PackedByteArray()
	albedo.resize(size * size * 4)
	orm.resize(size * size * 3)
	var heights := PackedFloat32Array()
	heights.resize(size * size)
	var px := Pixel.new()
	for y in range(size):
		for x in range(size):
			px.alpha = 0.0
			px.color = Color.BLACK
			px.height = 0.0
			px.roughness = 0.8
			px.metallic = 0.0
			px.occlusion = 1.0
			shade.call(Vector2((x + 0.5) / size, (y + 0.5) / size), px)
			var i := y * size + x
			albedo[i * 4] = int(clampf(px.color.r, 0.0, 1.0) * 255.0 + 0.5)
			albedo[i * 4 + 1] = int(clampf(px.color.g, 0.0, 1.0) * 255.0 + 0.5)
			albedo[i * 4 + 2] = int(clampf(px.color.b, 0.0, 1.0) * 255.0 + 0.5)
			albedo[i * 4 + 3] = int(clampf(px.alpha, 0.0, 1.0) * 255.0 + 0.5)
			orm[i * 3] = int(clampf(px.occlusion, 0.0, 1.0) * 255.0 + 0.5)
			orm[i * 3 + 1] = int(clampf(px.roughness, 0.0, 1.0) * 255.0 + 0.5)
			orm[i * 3 + 2] = int(clampf(px.metallic, 0.0, 1.0) * 255.0 + 0.5)
			heights[i] = px.height * px.alpha
	var variant := DecalVariant.new()
	variant.albedo = _texture(Image.create_from_data(size, size, false, Image.FORMAT_RGBA8, albedo))
	variant.normal = _texture(_normal_from_height(heights, size, bump_strength))
	variant.orm = _texture(Image.create_from_data(size, size, false, Image.FORMAT_RGB8, orm))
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
	var data := PackedByteArray()
	data.resize(size * size * 3)
	for y in range(size):
		for x in range(size):
			var left := heights[y * size + maxi(x - 1, 0)]
			var right := heights[y * size + mini(x + 1, size - 1)]
			var up := heights[maxi(y - 1, 0) * size + x]
			var down := heights[mini(y + 1, size - 1) * size + x]
			# OpenGL convention: +X right, +Y toward the top of the image.
			var n := Vector3((left - right) * strength * size * 0.02, (down - up) * strength * size * 0.02, 1.0).normalized()
			var i := (y * size + x) * 3
			data[i] = int((n.x * 0.5 + 0.5) * 255.0 + 0.5)
			data[i + 1] = int((n.y * 0.5 + 0.5) * 255.0 + 0.5)
			data[i + 2] = int((n.z * 0.5 + 0.5) * 255.0 + 0.5)
	return Image.create_from_data(size, size, false, Image.FORMAT_RGB8, data)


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
