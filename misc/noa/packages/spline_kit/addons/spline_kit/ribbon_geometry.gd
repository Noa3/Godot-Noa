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


## Collects the vertices of one ribbon. Used by [method build].
class Buffers:
	extends RefCounted
	var view_aligned := true
	var view := Vector3.DOWN
	var normal := Vector3.BACK
	var miter_limit := 3.0
	var texture_scale := Vector2.ONE
	var scale_v := false
	var points := PackedVector3Array()
	var widths := PackedFloat32Array()
	var colors := PackedColorArray()
	var vertices := PackedVector3Array()
	var normals := PackedVector3Array()
	var uvs := PackedVector2Array()
	var uv2s := PackedVector2Array()
	var vertex_colors := PackedColorArray()
	var custom0 := PackedFloat32Array()
	var custom1 := PackedFloat32Array()
	var indices := PackedInt32Array()

	## Adds one vertex around the point [param point] and returns its index.
	func add(point: int, sigma: float, t0: Vector3, t1: Vector3, s: float, kind: float, u: float, v: float, width_scale: float) -> int:
		var half := widths[point] * 0.5 * width_scale
		var position := points[point]
		if view_aligned:
			custom0.append_array(PackedFloat32Array([t0.x, t0.y, t0.z, half * sigma]))
			custom1.append_array(PackedFloat32Array([t1.x, t1.y, t1.z, s]))
			normals.push_back(Vector3.BACK)
		else:
			position += RibbonGeometry.offset(view, sigma, half, t0, t1, s, kind, miter_limit)
			normals.push_back(normal)
		vertices.push_back(position)
		uvs.push_back(Vector2(u, v * texture_scale.y if scale_v else v))
		uv2s.push_back(Vector2(kind, 0.0))
		vertex_colors.push_back(colors[point])
		return vertices.size() - 1

	func triangle(a: int, b: int, c: int) -> void:
		indices.push_back(a)
		indices.push_back(b)
		indices.push_back(c)


## The plain script version of [method build]: one pass, no native code. Faster than [method build_kernel] where
## [RibbonKernel] runs in the script VM, and the reference that the kernel is tested against.
static func build_script(points: PackedVector3Array, widths: PackedFloat32Array, colors: PackedColorArray, settings: Dictionary) -> Dictionary:
	var loop: bool = settings.get("loop", false)
	var corners: int = maxi(int(settings.get("corner_vertices", 0)), 0)
	var caps: int = maxi(int(settings.get("end_cap_vertices", 0)), 0)
	var texture_mode: int = settings.get("texture_mode", TextureMode.STRETCH)
	var texture_scale: Vector2 = settings.get("texture_scale", Vector2.ONE)

	var b := Buffers.new()
	b.view_aligned = settings.get("view_aligned", true)
	b.normal = settings.get("normal", Vector3.BACK)
	b.view = -b.normal
	b.miter_limit = settings.get("miter_limit", 3.0)
	b.texture_scale = texture_scale
	b.scale_v = texture_mode != TextureMode.STRETCH

	# Drop points that lie on top of their predecessor.
	for i in points.size():
		if b.points.size() > 0 and b.points[b.points.size() - 1].distance_squared_to(points[i]) < 1e-10:
			continue
		b.points.push_back(points[i])
		b.widths.push_back(widths[i] if i < widths.size() else 1.0)
		b.colors.push_back(colors[i] if i < colors.size() else Color.WHITE)
	if loop and b.points.size() > 1 and b.points[0].distance_squared_to(b.points[b.points.size() - 1]) < 1e-10:
		b.points.resize(b.points.size() - 1)
		b.widths.resize(b.widths.size() - 1)
		b.colors.resize(b.colors.size() - 1)
	var n := b.points.size()
	if n < 2 or (loop and n < 3):
		return {}
	var segments := n if loop else n - 1

	var direction := PackedVector3Array()
	var distance := PackedFloat32Array()
	distance.push_back(0.0)
	for i in segments:
		var d := b.points[(i + 1) % n] - b.points[i]
		var length := d.length()
		direction.push_back(d / length)
		distance.push_back(distance[i] + length)
	var total := distance[segments]

	var rounded := corners > 0
	var arc_steps := corners + 1
	var cap_steps := caps + 1

	# Direction of segment i, wrapping around (closed lines) or clamping (open ones).
	var dir_at := func(i: int) -> Vector3:
		return direction[((i % segments) + segments) % segments]
	# u at the start or the end of a segment.
	var u_at := func(segment: int, at_end: bool) -> float:
		var point := segment + (1 if at_end else 0)
		match texture_mode:
			TextureMode.STRETCH:
				return distance[point] / total
			TextureMode.TILE:
				return distance[point] * texture_scale.x
			TextureMode.DISTRIBUTE_PER_SEGMENT:
				return float(point) / float(segments)
			_:
				return texture_scale.x if at_end else 0.0

	for i in segments:
		var d: Vector3 = direction[i]
		var t_before: Vector3 = d
		if loop or i > 0:
			t_before = dir_at.call(i - 1)
		var t_after: Vector3 = d
		if loop or i < segments - 1:
			t_after = dir_at.call(i + 1)
		var kind_a := KIND_ROUND if (rounded and (loop or i > 0)) else KIND_MITER
		var kind_b := KIND_ROUND if (rounded and (loop or i < segments - 1)) else KIND_MITER
		var u_a: float = u_at.call(i, false)
		var u_b: float = u_at.call(i, true)
		var ls := b.add(i, 1.0, t_before, d, 1.0, kind_a, u_a, 0.0, 1.0)
		var rs := b.add(i, -1.0, t_before, d, 1.0, kind_a, u_a, 1.0, 1.0)
		var le := b.add((i + 1) % n, 1.0, d, t_after, 0.0, kind_b, u_b, 0.0, 1.0)
		var re := b.add((i + 1) % n, -1.0, d, t_after, 0.0, kind_b, u_b, 1.0, 1.0)
		b.triangle(ls, re, le)
		b.triangle(ls, rs, re)

	# Corner fans: at every joint the outer side follows an arc around the point.
	if rounded:
		var first_joint := 0 if loop else 1
		var last_joint := n if loop else n - 1
		for i in range(first_joint, last_joint):
			var t0: Vector3 = dir_at.call(i - 1)
			var t1: Vector3 = direction[i % segments]
			if t0.dot(t1) > 0.99999:
				continue
			var u: float = u_at.call(i % segments, false)
			for sigma in [1.0, -1.0]:
				var v_edge := 0.0 if sigma > 0.0 else 1.0
				# The fan is pinned to the opposite side's mitered corner vertex, so that it closes the gap between
				# the two segments' slanted end edges. On the inner side the arc collapses into one point and the
				# triangles are empty.
				var pivot := b.add(i, -sigma, t0, t1, 0.0, KIND_ROUND, u, 1.0 - v_edge, 1.0)
				var previous := b.add(i, sigma, t0, t1, 0.0, KIND_ROUND, u, v_edge, 1.0)
				for k in range(1, arc_steps + 1):
					var current := b.add(i, sigma, t0, t1, float(k) / float(arc_steps), KIND_ROUND, u, v_edge, 1.0)
					b.triangle(pivot, current, previous)
					previous = current

	# End caps: a half circle around the first and the last point.
	if caps > 0 and not loop:
		for end in 2:
			var point := n - 1 if end == 1 else 0
			var t: Vector3 = direction[segments - 1] if end == 1 else direction[0]
			var forward := t if end == 1 else -t
			var u: float = u_at.call(segments - 1, true) if end == 1 else u_at.call(0, false)
			var center := b.add(point, 1.0, t, forward, 0.0, KIND_CAP, u, 0.5, 0.0)
			var previous := b.add(point, 1.0, t, forward, 0.0, KIND_CAP, u, 0.0, 1.0)
			for k in range(1, cap_steps + 1):
				var s := float(k) / float(cap_steps)
				var current := b.add(point, 1.0, t, forward, s, KIND_CAP, u, 0.5 - 0.5 * cos(PI * s), 1.0)
				b.triangle(center, current, previous)
				previous = current

	var indices := b.indices
	# Flat ribbons: make every triangle face the viewer on the normal's side and drop empty ones.
	if not b.view_aligned:
		var fixed := PackedInt32Array()
		for t in range(0, indices.size(), 3):
			var ia := indices[t]
			var ib := indices[t + 1]
			var ic := indices[t + 2]
			var face := (b.vertices[ib] - b.vertices[ia]).cross(b.vertices[ic] - b.vertices[ia])
			if face.length_squared() < 1e-14:
				continue
			# Godot's front faces are clockwise, so the counter-clockwise normal must point away from the viewer.
			if face.dot(b.normal) > 0.0:
				fixed.append_array(PackedInt32Array([ia, ic, ib]))
			else:
				fixed.append_array(PackedInt32Array([ia, ib, ic]))
		indices = fixed

	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = b.vertices
	arrays[Mesh.ARRAY_NORMAL] = b.normals
	arrays[Mesh.ARRAY_COLOR] = b.vertex_colors
	arrays[Mesh.ARRAY_TEX_UV] = b.uvs
	arrays[Mesh.ARRAY_TEX_UV2] = b.uv2s
	arrays[Mesh.ARRAY_INDEX] = indices
	var flags := 0
	if b.view_aligned:
		arrays[Mesh.ARRAY_CUSTOM0] = b.custom0
		arrays[Mesh.ARRAY_CUSTOM1] = b.custom1
		flags = (Mesh.ARRAY_CUSTOM_RGBA_FLOAT << Mesh.ARRAY_FORMAT_CUSTOM0_SHIFT) | (Mesh.ARRAY_CUSTOM_RGBA_FLOAT << Mesh.ARRAY_FORMAT_CUSTOM1_SHIFT)
	return {"arrays": arrays, "flags": flags, "vertex_count": b.vertices.size(), "length": total}


## Builds the arrays for [method ArrayMesh.add_surface_from_arrays].
## [param points] in the node's space, [param widths] (full width) and [param colors] one per point.
## [param settings] keys: loop (bool), corner_vertices (int), end_cap_vertices (int), view_aligned (bool),
## normal (Vector3, the flat ribbon's surface normal), texture_mode (TextureMode), texture_scale (Vector2),
## miter_limit (float). Returns an empty dictionary when there are too few usable points; otherwise
## [code]{"arrays": Array, "flags": int, "vertex_count": int, "length": float}[/code].
##
## Uses [RibbonKernel] when its functions run as native code (an export for Linux or Windows), and the plain script
## version otherwise; both give the same mesh.
static func build(points: PackedVector3Array, widths: PackedFloat32Array, colors: PackedColorArray, settings: Dictionary) -> Dictionary:
	if RibbonKernel.is_native():
		return build_kernel(points, widths, colors, settings)
	return build_script(points, widths, colors, settings)


## The same as [method build], always through [RibbonKernel] (native code where there is some, the script VM otherwise).
static func build_kernel(points: PackedVector3Array, widths: PackedFloat32Array, colors: PackedColorArray, settings: Dictionary) -> Dictionary:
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
