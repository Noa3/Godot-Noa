class_name ImpostorMath
extends RefCounted
## CPU twins of the arithmetic in impostor.gdshader and lod_fade.gdshaderinc, used by the baker and
## by the tests. The shader and these functions must agree: frame (i, j) is captured along
## [method frame_dir] and the shader looks it up again with the inverse mapping.

const REFERENCE_HEIGHT := 25.0


static func _sign(x: float) -> float:
	return 1.0 if x >= 0.0 else -1.0


## Direction of frame (i, j). With [param sphere] false the frames cover the upper hemisphere
## (hemi-octahedral: uv = (i, j) / (grid - 1), boundary = horizon, center = zenith). With [param sphere]
## true they cover the whole sphere (octahedral map, the lower hemisphere folded into the corners).
static func frame_dir(i: int, j: int, grid: int, sphere := false) -> Vector3:
	var t := Vector2(float(i) / (grid - 1), float(j) / (grid - 1)) * 2.0 - Vector2.ONE
	if sphere:
		var h := 1.0 - absf(t.x) - absf(t.y)
		if h < 0.0:
			t = Vector2((1.0 - absf(t.y)) * _sign(t.x), (1.0 - absf(t.x)) * _sign(t.y))
		return Vector3(t.x, h, t.y).normalized()
	var p := Vector2(t.x + t.y, t.x - t.y) * 0.5
	var y := 1.0 - absf(p.x) - absf(p.y)
	return Vector3(p.x, maxf(y, 0.0), p.y).normalized()


## Inverse of [method frame_dir]: the (fractional) frame position of a direction (on the upper hemisphere,
## or anywhere with [param sphere]).
static func oct_cell(d: Vector3, grid: int, sphere := false) -> Vector2:
	var p := Vector2(d.x, d.z) / (absf(d.x) + absf(d.y) + absf(d.z))
	if sphere:
		if d.y < 0.0:
			p = Vector2((1.0 - absf(p.y)) * _sign(p.x), (1.0 - absf(p.x)) * _sign(p.y))
		return (p * 0.5 + Vector2(0.5, 0.5)) * (grid - 1)
	var t := Vector2(p.x + p.y, p.x - p.y)
	return (t * 0.5 + Vector2(0.5, 0.5)) * (grid - 1)


## The camera basis of a capture along [param d] (same as the shader's frame_uv): x to the right, y up
## in the image, z towards the camera.
static func capture_basis(d: Vector3) -> Basis:
	var up := Vector3.UP if absf(d.y) < 0.999 else Vector3(0.0, 0.0, -1.0)
	return Basis.looking_at(-d, up)


## Distance band of a layer for an object of [param height] meters: [code]band[/code] is
## (in_start, in_end, out_start, out_end) for a 25 m object.
static func band_for_height(band: Vector4, height: float) -> Vector4:
	var k := clampf(height / REFERENCE_HEIGHT, 0.35, 1.6)
	return Vector4(band.x * k, band.y * k, band.z * k if band.z > 0.0 else 0.0, band.w * k if band.z > 0.0 else 0.0)


## Does the layer draw the pixel with dither value [param t] at distance [param d]?
static func keep(band: Vector4, d: float, t: float) -> bool:
	var vin := smoothstep(band.x, band.y, d) if band.y > 0.0 else 1.0
	var vout := 1.0 - smoothstep(band.z, band.w, d) if band.w > 0.0 else 1.0
	return t >= 1.0 - vin and t < vout


## The per-pixel dither threshold in [0, 1) of the shader (interleaved gradient noise).
static func dither(frag: Vector2) -> float:
	var f := frag.floor()
	var inner := f.dot(Vector2(0.06711056, 0.00583715))
	var outer := 52.9829189 * (inner - floorf(inner))
	return outer - floorf(outer)


## Page, column and row (in frames) of a slot of the shared page array.
static func slot_rect(slot: int, page_frames: int) -> Vector3i:
	var per_page := page_frames * page_frames
	var r := slot % per_page
	return Vector3i(slot / per_page, r % page_frames, r / page_frames)


## The cells of a grid x grid view mask (index = i + j * grid) that must exist, widened by [param margin]
## cells in every direction (safety margin around the views that are really needed).
static func widen_mask(mask: PackedByteArray, grid: int, margin: int) -> PackedByteArray:
	var out := mask.duplicate()
	for j in grid:
		for i in grid:
			if mask[i + j * grid] == 0:
				continue
			for dj in range(-margin, margin + 1):
				for di in range(-margin, margin + 1):
					var x := i + di
					var y := j + dj
					if x >= 0 and y >= 0 and x < grid and y < grid:
						out[x + y * grid] = 1
	return out


## The view cells that a camera at [param positions] (object space, relative to the model center) can see
## the model from, as a mask for [method ImpostorBaker.bake].
static func views_from_positions(positions: PackedVector3Array, grid: int, sphere: bool) -> PackedByteArray:
	var mask := PackedByteArray()
	mask.resize(grid * grid)
	for p in positions:
		var d := p.normalized()
		if not sphere:
			d.y = maxf(d.y, 0.0)
			d = d.normalized()
		var c := oct_cell(d, grid, sphere)
		var i0 := clampi(int(floorf(c.x)), 0, grid - 2)
		var j0 := clampi(int(floorf(c.y)), 0, grid - 2)
		for dj in 2:
			for di in 2:
				mask[(i0 + di) + (j0 + dj) * grid] = 1
	return mask


## Strips: the impostor quad is drawn as this many horizontal strips, each only as wide as the object is
## there. The atlas stores, for every patch of four neighbouring views (the views one quad blends) and every
## band, the columns the silhouette of the object covers from any direction inside the patch.
const STRIP_BANDS := 8
## A pixel counts as part of the silhouette from this coverage on (the shader draws from 0.5).
const STRIP_ALPHA := 0.4
## The widest strip table: the smallest texture width every renderer has.
const STRIP_MAX_WIDTH := 2048


## Direction of the (fractional) frame position [param cell] (see [method frame_dir]).
static func cell_dir(cell: Vector2, grid: int, sphere := false) -> Vector3:
	var t := cell / (grid - 1) * 2.0 - Vector2.ONE
	if sphere:
		var h := 1.0 - absf(t.x) - absf(t.y)
		if h < 0.0:
			t = Vector2((1.0 - absf(t.y)) * _sign(t.x), (1.0 - absf(t.x)) * _sign(t.y))
		return Vector3(t.x, h, t.y).normalized()
	var p := Vector2(t.x + t.y, t.x - t.y) * 0.5
	var y := 1.0 - absf(p.x) - absf(p.y)
	return Vector3(p.x, maxf(y, 0.0), p.y).normalized()


## The silhouette record of one picture ([param image], alpha = coverage): per band two bytes (column min,
## column max) in 1/255 of the picture width, rounded outwards. An empty band is (255, 0).
@warning_ignore("integer_division")
static func strips_of_picture(image: Image, bands := STRIP_BANDS) -> PackedByteArray:
	var out := PackedByteArray()
	out.resize(bands * 2)
	var w := image.get_width()
	var h := image.get_height()
	var data := image
	if image.get_format() != Image.FORMAT_RGBA8:
		data = image.duplicate() as Image
		data.convert(Image.FORMAT_RGBA8)
	var bytes := data.get_data()
	var cut := int(STRIP_ALPHA * 255.0)
	var grow := maxi(2, h / 32)
	for m in bands:
		var x_min := w
		var x_max := -1
		# rows a little beyond the band count too: a blended picture can reach over the edge of a band
		for y in range(maxi(m * h / bands - grow, 0), mini((m + 1) * h / bands + grow, h)):
			var row := y * w * 4 + 3
			for x in w:
				if bytes[row + x * 4] > cut:
					if x < x_min:
						x_min = x
					if x > x_max:
						x_max = x
		if x_max < 0:
			out[m * 2] = 255
			out[m * 2 + 1] = 0
		else:
			out[m * 2] = clampi(floori(float(x_min) / w * 255.0), 0, 255)
			out[m * 2 + 1] = clampi(ceili(float(x_max + 1) / w * 255.0), 0, 255)
	return out


## Keeps the coverage of every picture when the mip levels shrink it (alpha-tested foliage thins out: a leaf
## that fills 30 % of a texel at level 3 has alpha 0.3 and vanishes at the 0.5 test). [param page] is a
## page of pictures of [param frame] pixels with [param frame_count] pictures per side, with mip levels.
## Per picture and level the alpha is raised until as many texels pass 0.5 as passed at level 0 (relative to
## the picture size), by at most [param max_boost]. Returns the new page.
@warning_ignore("integer_division")
static func keep_coverage_in_mips(page: Image, frame: int, frame_count: int, max_boost := 4.0) -> Image:
	var data := page.get_data()
	var size := page.get_width()
	var levels := page.get_mipmap_count()
	var base := page.get_mipmap_offset(0)
	for fy in frame_count:
		for fx in frame_count:
			var passing := 0
			for y in frame:
				var row := base + ((fy * frame + y) * size + fx * frame) * 4 + 3
				for x in frame:
					if data[row + x * 4] >= 128:
						passing += 1
			if passing == 0:
				continue
			var fraction := float(passing) / float(frame * frame)
			for level in range(1, levels + 1):
				var fsize := frame >> level
				var psize := size >> level
				if fsize < 2:
					break
				var offset := page.get_mipmap_offset(level)
				var alphas := PackedByteArray()
				for y in fsize:
					var row := offset + ((fy * fsize + y) * psize + fx * fsize) * 4 + 3
					for x in fsize:
						alphas.append(data[row + x * 4])
				var target := clampi(roundi(fraction * fsize * fsize), 1, alphas.size())
				alphas.sort()
				var reach := alphas[alphas.size() - target]
				if reach >= 128 or reach == 0:
					continue
				var boost := minf(127.5 / reach, max_boost)
				for y in fsize:
					var row := offset + ((fy * fsize + y) * psize + fx * fsize) * 4 + 3
					for x in fsize:
						data[row + x * 4] = mini(int(data[row + x * 4] * boost + 0.5), 255)
	return Image.create_from_data(size, size, levels > 0, page.get_format(), data)
