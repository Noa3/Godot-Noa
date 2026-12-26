class_name RibbonGeometry
extends RefCounted
## Builds the mesh arrays of a ribbon: a strip along a list of points with a width and a colour per
## point, optional rounded corners and end caps, and Unity-style texture modes.
##
## Every vertex is described by a center point and an "offset recipe" (two tangents, a side, a width and
## an arc parameter). [method offset] turns the recipe into the real offset. For the flat alignments
## ([constant RibbonLine3D.Alignment.TRANSFORM_Z] and [constant RibbonLine3D.Alignment.LOCAL_Y]) the offset is added here,
## for [constant RibbonLine3D.Alignment.VIEW] it is left to the vertex shader (ribbon_billboard.gdshaderinc), which has the
## same function and gets the recipe in CUSTOM0, CUSTOM1 and UV2. Keep the two in step.

## Vertex kinds, stored in UV2.x.
const KIND_MITER := 0.0  # a plain joint: the offset is the mitered offset on both sides
const KIND_ROUND := 1.0  # a joint with rounded corners: the outer side follows an arc
const KIND_CAP := 2.0  # an end cap vertex: half circle from one side through the forward direction to the other

## How the texture runs along the line, as in Unity's Line Renderer.
enum TextureMode {
	## The whole line shows the texture once.
	STRETCH,
	## The texture repeats every [code]1 / texture_scale.x[/code] meters.
	TILE,
	## The texture is spread evenly over the points, whatever the distances between them.
	DISTRIBUTE_PER_SEGMENT,
	## Every segment shows the texture [code]texture_scale.x[/code] times.
	REPEAT_PER_SEGMENT,
}


## The offset of one vertex from its center point.
## [param view] points from the viewer to the vertex (for a flat ribbon: the negated surface normal),
## [param sigma] is +1 for the left and -1 for the right side, [param t0] the direction of the segment
## before the joint, [param t1] the direction of the one after it (for a cap: the forward direction of
## the cap), [param s] runs from 0 to 1 along the corner arc or the cap.
static func offset(view: Vector3, sigma: float, width: float, t0: Vector3, t1: Vector3, s: float, kind: float, miter_limit: float) -> Vector3:
	var b0 := (view.cross(t0)).normalized() * sigma
	if kind > 1.5:
		return width * (cos(PI * s) * b0 + sin(PI * s) * t1)
	var b1 := (view.cross(t1)).normalized() * sigma
	var c := b0.dot(b1)
	var miter := (b0 + b1) / maxf(1.0 + c, 0.0001)
	var miter_length := miter.length()
	if miter_length > miter_limit:
		miter *= miter_limit / miter_length
	if kind < 0.5 or b0.dot(t1) > 0.0:
		return width * miter
	var a := acos(clampf(c, -1.0, 1.0))
	if a < 0.0001:
		return width * b0
	if a > 3.1405:
		return width * (cos(PI * s) * b0 + sin(PI * s) * t0)
	return width * (sin((1.0 - s) * a) * b0 + sin(s * a) * b1) / sin(a)


## Builds the arrays for [method ArrayMesh.add_surface_from_arrays].
## [param points] in the node's space, [param widths] (full width) and [param colors] one per point.
## [param settings] keys: loop (bool), corner_vertices (int), end_cap_vertices (int), view_aligned (bool),
## normal (Vector3, the flat ribbon's surface normal), texture_mode (TextureMode), texture_scale (Vector2),
## miter_limit (float). Returns an empty dictionary when there are too few usable points; otherwise
## [code]{"arrays": Array, "flags": int, "vertex_count": int, "length": float}[/code].
##
## The calculation is done by [RibbonKernel] (native code in an export, the script VM otherwise).
static func build(points: PackedVector3Array, widths: PackedFloat32Array, colors: PackedColorArray, settings: Dictionary) -> Dictionary:
	var loop: bool = settings.get("loop", false)
	var corners: int = maxi(int(settings.get("corner_vertices", 0)), 0)
	var caps: int = maxi(int(settings.get("end_cap_vertices", 0)), 0)
	var texture_mode: int = settings.get("texture_mode", TextureMode.STRETCH)
	var texture_scale: Vector2 = settings.get("texture_scale", Vector2.ONE)
	var view_aligned: bool = settings.get("view_aligned", true)
	var normal: Vector3 = settings.get("normal", Vector3.BACK)
	var miter_limit: float = settings.get("miter_limit", 3.0)

	var prepared := RibbonKernel.prepare(points, widths, colors.to_byte_array().to_float32_array(), loop)
	var n := prepared.size() / 8
	if n < 2 or (loop and n < 3):
		return {}
	var built := RibbonKernel.vertices(prepared, PackedFloat32Array([
			1.0 if loop else 0.0, corners, caps, 1.0 if view_aligned else 0.0, normal.x, normal.y, normal.z,
			texture_mode, texture_scale.x, texture_scale.y, miter_limit]))
	var count := int(built[0])
	var length := built[2]
	var at := 4
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = _cut(built, at, count * 3).to_vector3_array()
	at += count * 3
	arrays[Mesh.ARRAY_NORMAL] = _cut(built, at, count * 3).to_vector3_array()
	at += count * 3
	arrays[Mesh.ARRAY_TEX_UV] = _cut(built, at, count * 2).to_vector2_array()
	at += count * 2
	arrays[Mesh.ARRAY_TEX_UV2] = _cut(built, at, count * 2).to_vector2_array()
	at += count * 2
	arrays[Mesh.ARRAY_COLOR] = _cut(built, at, count * 4).to_color_array()
	at += count * 4
	var flags := 0
	if view_aligned:
		arrays[Mesh.ARRAY_CUSTOM0] = built.slice(at, at + count * 4)
		at += count * 4
		arrays[Mesh.ARRAY_CUSTOM1] = built.slice(at, at + count * 4)
		flags = (Mesh.ARRAY_CUSTOM_RGBA_FLOAT << Mesh.ARRAY_FORMAT_CUSTOM0_SHIFT) | (Mesh.ARRAY_CUSTOM_RGBA_FLOAT << Mesh.ARRAY_FORMAT_CUSTOM1_SHIFT)
	arrays[Mesh.ARRAY_INDEX] = RibbonKernel.indices(built, view_aligned, normal)
	return {"arrays": arrays, "flags": flags, "vertex_count": count, "length": length}


# Floats [from, from + count) of [param data] as bytes, ready for to_vector3_array() and the like.
static func _cut(data: PackedFloat32Array, from: int, count: int) -> PackedByteArray:
	return data.slice(from, from + count).to_byte_array()
