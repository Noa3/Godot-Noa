@tool
class_name LevelUV
extends RefCounted
## Texture placement per face. The coordinates come from the face's own plane, so moving a vertex of
## a neighbour never drags the texture of this face, and a wall keeps its texture upright.
##
## uv = rotate(offset + scale * (p . u, p . v)) with p the vertex in the block's local space and (u, v)
## the direction the texture runs in the plane of the face. scale is repeats per meter.


## The directions (u, v) in which the texture runs on face f.
static func axes(m: LevelMesh, f: int) -> Array:
	var n := m.face_normal(f)
	if m.face_uv_mode[f] == LevelMesh.UV_FACE:
		var loop: PackedInt32Array = m.faces[f]
		var best := Vector3.RIGHT
		var best_length := -1.0
		for i in loop.size():
			var edge := m.positions[loop[(i + 1) % loop.size()]] - m.positions[loop[i]]
			if edge.length_squared() > best_length:
				best_length = edge.length_squared()
				best = edge
		var u := (best - n * best.dot(n)).normalized()
		return [u, u.cross(n)]
	var ax := absf(n.x)
	var ay := absf(n.y)
	var az := absf(n.z)
	if ay >= ax and ay >= az:
		return [Vector3.RIGHT, Vector3(0, 0, 1.0 if n.y > 0.0 else -1.0)]
	var side := Vector3(signf(n.x), 0, 0) if ax >= az else Vector3(0, 0, signf(n.z))
	return [Vector3.UP.cross(side), Vector3(0, -1, 0)]


## The texture coordinate of point p (on face f's plane) before offset, scale and rotation.
static func _raw(axes_of_face: Array, p: Vector3) -> Vector2:
	return Vector2(p.dot(axes_of_face[0]), p.dot(axes_of_face[1]))


static func _place(m: LevelMesh, f: int, raw: Vector2) -> Vector2:
	var scaled := raw * m.face_uv_scale[f]
	var angle := deg_to_rad(m.face_uv_rotation[f])
	if angle != 0.0:
		scaled = scaled.rotated(angle)
	return scaled + m.face_uv_offset[f]


## The texture coordinate of point p on face f.
static func uv_at(m: LevelMesh, f: int, p: Vector3, axes_of_face: Array = []) -> Vector2:
	if axes_of_face.is_empty():
		axes_of_face = axes(m, f)
	return _place(m, f, _raw(axes_of_face, p))


## Direction (in 3D) in which the texture coordinate u grows, for tangents.
static func tangent_of(m: LevelMesh, f: int, axes_of_face: Array = []) -> Vector3:
	if axes_of_face.is_empty():
		axes_of_face = axes(m, f)
	var angle := deg_to_rad(m.face_uv_rotation[f])
	var s := m.face_uv_scale[f]
	# u_out = s.x * (c * a - sn * b) with a = p.U, b = p.V (rotation applied after the scaling)
	var c := cos(angle)
	var sn := sin(angle)
	var du: Vector3 = (axes_of_face[0] * (c * s.x) - axes_of_face[1] * (sn * s.y))
	if du.length_squared() < 1e-12:
		return axes_of_face[0]
	return du.normalized()


## Scales and moves the texture so it covers the face once, from 0 to 1 in both directions.
static func fit(m: LevelMesh, f: int) -> void:
	m.face_uv_scale[f] = Vector2.ONE
	m.face_uv_offset[f] = Vector2.ZERO
	m.face_uv_rotation[f] = 0.0
	var ax := axes(m, f)
	var lo := Vector2(INF, INF)
	var hi := Vector2(-INF, -INF)
	for v in m.faces[f]:
		var raw := _raw(ax, m.positions[v])
		lo = lo.min(raw)
		hi = hi.max(raw)
	var size := (hi - lo).max(Vector2(1e-6, 1e-6))
	var scale := Vector2(1.0 / size.x, 1.0 / size.y)
	m.face_uv_scale[f] = scale
	m.face_uv_offset[f] = -lo * scale


static func copy_placement(m: LevelMesh, src: int, dst: int) -> void:
	m.face_uv_mode[dst] = m.face_uv_mode[src]
	m.face_uv_offset[dst] = m.face_uv_offset[src]
	m.face_uv_scale[dst] = m.face_uv_scale[src]
	m.face_uv_rotation[dst] = m.face_uv_rotation[src]


static func reset(m: LevelMesh, f: int) -> void:
	m.face_uv_mode[f] = LevelMesh.UV_WORLD
	m.face_uv_offset[f] = Vector2.ZERO
	m.face_uv_scale[f] = Vector2.ONE
	m.face_uv_rotation[f] = 0.0
