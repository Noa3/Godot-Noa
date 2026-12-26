class_name ImpostorMath
extends RefCounted
## CPU twins of the arithmetic in impostor.gdshader and lod_fade.gdshaderinc, used by the baker and
## by the tests. The shader and these functions must agree: frame (i, j) is captured along
## [method frame_dir] and the shader looks it up again with the inverse mapping.

const REFERENCE_HEIGHT := 25.0


## Hemi-octahedral direction of frame (i, j): uv = (i, j) / (grid - 1), boundary = horizon, centre = zenith.
static func frame_dir(i: int, j: int, grid: int) -> Vector3:
	var t := Vector2(float(i) / (grid - 1), float(j) / (grid - 1)) * 2.0 - Vector2.ONE
	var p := Vector2(t.x + t.y, t.x - t.y) * 0.5
	var y := 1.0 - absf(p.x) - absf(p.y)
	return Vector3(p.x, maxf(y, 0.0), p.y).normalized()


## Inverse of [method frame_dir]: the (fractional) frame position of a direction on the upper hemisphere.
static func oct_cell(d: Vector3, grid: int) -> Vector2:
	var p := Vector2(d.x, d.z) / (absf(d.x) + absf(d.y) + absf(d.z))
	var t := Vector2(p.x + p.y, p.x - p.y)
	return (t * 0.5 + Vector2(0.5, 0.5)) * (grid - 1)


## The camera basis of a capture along [param d] (same as the shader's frame_uv): x to the right, y up
## in the image, z towards the camera.
static func capture_basis(d: Vector3) -> Basis:
	var up := Vector3.UP if absf(d.y) < 0.999 else Vector3(0.0, 0.0, -1.0)
	return Basis.looking_at(-d, up)


## Distance band of a layer for an object of [param height] metres: [code]band[/code] is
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
