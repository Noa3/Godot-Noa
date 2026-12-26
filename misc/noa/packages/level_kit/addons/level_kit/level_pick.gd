@tool
class_name LevelPick
extends RefCounted
## Finding mesh elements under the mouse. All functions take the camera, the block's global transform and a
## position in the viewport (pixels).


static func _screen(camera: Camera3D, xform: Transform3D, p: Vector3) -> Variant:
	var world := xform * p
	if camera.is_position_behind(world):
		return null
	return camera.unproject_position(world)


## The vertex closest to pos within radius pixels, or -1.
static func vertex(m: LevelMesh, camera: Camera3D, xform: Transform3D, pos: Vector2, radius := 12.0) -> int:
	var best := -1
	var best_distance := radius
	for v in m.positions.size():
		var s: Variant = _screen(camera, xform, m.positions[v])
		if s != null and (s as Vector2).distance_to(pos) < best_distance:
			best_distance = (s as Vector2).distance_to(pos)
			best = v
	return best


## The edge closest to pos within radius pixels as Vector2i(a, b), or Vector2i(-1, -1).
static func edge(m: LevelMesh, camera: Camera3D, xform: Transform3D, pos: Vector2, radius := 10.0) -> Vector2i:
	var best := Vector2i(-1, -1)
	var best_distance := radius
	for e: Vector2i in m.unique_edges():
		var a: Variant = _screen(camera, xform, m.positions[e.x])
		var b: Variant = _screen(camera, xform, m.positions[e.y])
		if a == null or b == null:
			continue
		var closest := Geometry2D.get_closest_point_to_segment(pos, a, b)
		if closest.distance_to(pos) < best_distance:
			best_distance = closest.distance_to(pos)
			best = e
	return best


## The nearest face the ray under pos hits, or -1.
static func face(m: LevelMesh, camera: Camera3D, xform: Transform3D, pos: Vector2) -> int:
	var inverse := xform.affine_inverse()
	var origin := inverse * camera.project_ray_origin(pos)
	var direction := (inverse.basis * camera.project_ray_normal(pos)).normalized()
	var best := -1
	var best_distance := INF
	for f in m.faces.size():
		var loop: PackedInt32Array = m.faces[f]
		var tris := LevelBuild.triangulate_face(m, f)
		for t in range(0, tris.size(), 3):
			var hit: Variant = Geometry3D.ray_intersects_triangle(origin, direction,
					m.positions[loop[tris[t]]], m.positions[loop[tris[t + 1]]], m.positions[loop[tris[t + 2]]])
			if hit != null:
				var distance := origin.distance_to(hit)
				if distance < best_distance:
					best_distance = distance
					best = f
	return best


## Everything of the given mode whose points lie inside the rectangle (vertices: the vertex, edges: both
## ends, faces: the middle). Returns vertex numbers, edge keys or face numbers.
static func in_rect(m: LevelMesh, camera: Camera3D, xform: Transform3D, rect: Rect2, mode: int) -> Array:
	var found: Array = []
	match mode:
		LevelSelection.Mode.VERTEX:
			for v in m.positions.size():
				var s: Variant = _screen(camera, xform, m.positions[v])
				if s != null and rect.has_point(s):
					found.append(v)
		LevelSelection.Mode.EDGE:
			for e: Vector2i in m.unique_edges():
				var a: Variant = _screen(camera, xform, m.positions[e.x])
				var b: Variant = _screen(camera, xform, m.positions[e.y])
				if a != null and b != null and rect.has_point(a) and rect.has_point(b):
					found.append(LevelMesh.edge_key(e.x, e.y))
		LevelSelection.Mode.FACE:
			for f in m.faces.size():
				var s: Variant = _screen(camera, xform, m.face_center(f))
				if s != null and rect.has_point(s):
					found.append(f)
	return found
