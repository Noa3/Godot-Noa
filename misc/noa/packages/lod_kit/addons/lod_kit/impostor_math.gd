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
