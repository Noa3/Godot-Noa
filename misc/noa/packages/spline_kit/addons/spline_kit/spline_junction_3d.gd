@tool
class_name SplineJunction3D
extends Node3D
## A crossing or a T-junction where two or more roads meet. Add the roads (any [Path3D], best a [SplinePath3D]) to
## [member connections]; the end of each road that lies closest to this node becomes a mouth, and the junction fills
## the space between the mouths with a surface, rounding the corners between neighboring roads.
##
## Put the node where the roads meet. [method snap_paths] moves the ends of the roads to [member mouth_distance] from
## the node and turns them to point at it, so that a junction can be drawn by dragging roads towards a point.

## The roads that meet here. Each end closest to this node is used.
@export var connections: Array[NodePath] = []:
	set(value):
		connections = value
		_connect_paths()
		queue_rebuild()
## Width of the road at a mouth, multiplied with the width factor of the road's end point.
@export_range(0.1, 100.0, 0.05, "or_greater", "suffix:m") var width := 6.4:
	set(value):
		width = value
		queue_rebuild()
## How round the corners between two roads are: 0 is a straight cut, 1 follows the edges of both roads into the corner.
@export_range(0.0, 1.0, 0.01) var corner_rounding := 1.0:
	set(value):
		corner_rounding = value
		queue_rebuild()
## Number of points on each rounded corner.
@export_range(1, 32, 1) var corner_segments := 8:
	set(value):
		corner_segments = value
		queue_rebuild()
## Distance from this node at which [method snap_paths] puts the ends of the roads.
@export_range(0.5, 200.0, 0.1, "or_greater", "suffix:m") var mouth_distance := 6.0
@export var material: Material:
	set(value):
		material = value
		if _mesh_node != null:
			_mesh_node.material_override = material
## Meters per texture repeat (the surface is mapped from above).
@export_range(0.1, 100.0, 0.1, "or_greater", "suffix:m") var uv_scale := 8.0:
	set(value):
		uv_scale = value
		queue_rebuild()
@export var cast_shadow := GeometryInstance3D.SHADOW_CASTING_SETTING_ON:
	set(value):
		cast_shadow = value
		if _mesh_node != null:
			_mesh_node.cast_shadow = value
@export_group("Curbs and shoulders")
## Take the curb, the shoulder and the materials from the first connected road that has a [SplineMesh3D] with a
## [method SplineProfile.road] profile, so that they run on round the corners seamlessly.
@export var match_road := true:
	set(value):
		match_road = value
		queue_rebuild()
@export_range(0.0, 1.0, 0.005, "or_greater", "suffix:m") var curb_height := 0.0:
	set(value):
		curb_height = value
		queue_rebuild()
@export_range(0.0, 2.0, 0.005, "or_greater", "suffix:m") var curb_width := 0.3:
	set(value):
		curb_width = value
		queue_rebuild()
## Width of the soft verge that is draped onto the ground beyond the curb (needs a ground).
@export_range(0.0, 20.0, 0.05, "or_greater", "suffix:m") var shoulder := 0.0:
	set(value):
		shoulder = value
		queue_rebuild()
@export var curb_material: Material:
	set(value):
		curb_material = value
		queue_rebuild()
@export var shoulder_material: Material:
	set(value):
		shoulder_material = value
		queue_rebuild()
@export_group("Ground")
@export var ground_mode := SplineGround.Mode.NONE:
	set(value):
		ground_mode = value
		queue_rebuild()
@export_flags_3d_physics var ground_mask := 1:
	set(value):
		ground_mask = value
		queue_rebuild()
@export var ground_node: NodePath:
	set(value):
		ground_node = value
		queue_rebuild()
## Height of the surface above the ground.
@export_range(-1.0, 1.0, 0.005, "or_greater", "or_less", "suffix:m") var ground_offset := 0.05:
	set(value):
		ground_offset = value
		queue_rebuild()

const _MESH_NAME := "SplineJunctionMesh"
const _EDGE_NAME := "SplineJunctionEdge"

var _mesh_node: MeshInstance3D
var _edge_node: MeshInstance3D
var _connected: Array[Path3D] = []
var _queued := false
var _triangles := 0
var _mouths := 0


class Mouth:
	var position: Vector3  # world, the middle of the road's end
	var out: Vector3  # world, flat, pointing away from the junction
	var half_width: float
	var angle: float
	var left: Vector3
	var right: Vector3


func _ready() -> void:
	set_notify_transform(true)
	_connect_paths()
	rebuild()


func _exit_tree() -> void:
	_disconnect_paths()


func _notification(what: int) -> void:
	if what == NOTIFICATION_TRANSFORM_CHANGED:
		queue_rebuild()


func queue_rebuild() -> void:
	if _queued or not is_inside_tree():
		return
	_queued = true
	_flush.call_deferred()


func _flush() -> void:
	_queued = false
	if is_inside_tree():
		rebuild()


## Number of roads that meet here (at the last rebuild).
func get_mouth_count() -> int:
	return _mouths


func get_triangle_count() -> int:
	return _triangles


func _resolve_paths() -> Array[Path3D]:
	var result: Array[Path3D] = []
	for np in connections:
		var node := get_node_or_null(np)
		if node is Path3D and (node as Path3D).curve != null and (node as Path3D).curve.point_count >= 2:
			result.append(node)
	return result


func _connect_paths() -> void:
	_disconnect_paths()
	if not is_inside_tree():
		return
	for path in _resolve_paths():
		if not path.curve_changed.is_connected(queue_rebuild):
			path.curve_changed.connect(queue_rebuild)
		_connected.append(path)


func _disconnect_paths() -> void:
	for path in _connected:
		if is_instance_valid(path) and path.curve_changed.is_connected(queue_rebuild):
			path.curve_changed.disconnect(queue_rebuild)
	_connected.clear()


# Index (0 first, 1 last) of the end of the curve that lies closest to the junction.
func _closest_end(path: Path3D) -> int:
	var curve := path.curve
	var here := global_position
	var first := path.global_transform * curve.get_point_position(0)
	var last := path.global_transform * curve.get_point_position(curve.point_count - 1)
	return 0 if first.distance_squared_to(here) <= last.distance_squared_to(here) else 1


func _collect_mouths() -> Array[Mouth]:
	var mouths: Array[Mouth] = []
	for path in _resolve_paths():
		var curve := path.curve
		var length := curve.get_baked_length()
		if length < 0.01:
			continue
		var end := _closest_end(path)
		var offset := 0.0 if end == 0 else length
		var frame := curve.sample_baked_with_rotation(minf(offset, length - 0.0005) if end == 1 else 0.0, true, true)
		var to_world := path.global_transform
		var mouth := Mouth.new()
		mouth.position = to_world * frame.origin
		var forward: Vector3 = to_world.basis * (-frame.basis.z)
		# The road leaves the junction in the direction of travel at the start and against it at the end.
		var out := forward if end == 0 else -forward
		out.y = 0.0
		if out.length_squared() < 1e-8:
			continue
		mouth.out = out.normalized()
		var factor := 1.0
		if path is SplinePath3D:
			factor = (path as SplinePath3D).get_width_scale(offset)
		mouth.half_width = width * 0.5 * factor
		mouth.angle = atan2(mouth.out.x, -mouth.out.z)
		var right := mouth.out.cross(Vector3.UP).normalized()
		mouth.right = mouth.position + right * mouth.half_width
		mouth.left = mouth.position - right * mouth.half_width
		mouths.append(mouth)
	mouths.sort_custom(func(a: Mouth, b: Mouth) -> bool: return a.angle < b.angle)
	return mouths


func _flat_intersection(a: Vector3, da: Vector3, b: Vector3, db: Vector3) -> Variant:
	# Intersection of the lines a + da * s and b + db * t in the XZ plane, or null when they are parallel.
	var det := da.x * db.z - da.z * db.x
	if absf(det) < 1e-4:
		return null
	var diff := b - a
	var s := (diff.x * db.z - diff.z * db.x) / det
	return a + da * s


func rebuild() -> void:
	_triangles = 0
	_mouths = 0
	if _mesh_node == null:
		_mesh_node = get_node_or_null(_MESH_NAME) as MeshInstance3D
	if _mesh_node == null:
		_mesh_node = MeshInstance3D.new()
		_mesh_node.name = _MESH_NAME
		add_child(_mesh_node, false, Node.INTERNAL_MODE_BACK)
	_mesh_node.material_override = material
	_mesh_node.cast_shadow = cast_shadow
	var mouths := _collect_mouths()
	_mouths = mouths.size()
	if mouths.size() < 2:
		_mesh_node.mesh = null
		return
	var ground: SplineGround = null
	if ground_mode != SplineGround.Mode.NONE:
		var gnode: Node = get_node_or_null(ground_node) if not ground_node.is_empty() else null
		ground = SplineGround.make(self, ground_mode, ground_mask, gnode)
		if ground != null and not ground.is_active():
			ground = null

	# The outline: across each mouth from left to right, then round the corner to the next road's left side.
	var ring := PackedVector3Array()
	var corners: Array[PackedVector3Array] = []
	var count := mouths.size()
	for i in count:
		var a := mouths[i]
		var b := mouths[(i + 1) % count]
		ring.push_back(a.left)
		ring.push_back(a.right)
		var from := a.right
		var to := b.left
		var middle := (from + to) * 0.5
		var control := middle
		if corner_rounding > 0.0 and count > 1:
			var hit: Variant = _flat_intersection(from, a.out, to, b.out)
			if hit != null:
				var corner: Vector3 = hit
				# The road edges run on towards the node, so a real corner lies behind both mouths (not in front, not far).
				var s1 := -(corner - from).dot(a.out)
				var s2 := -(corner - to).dot(b.out)
				var reach := maxf(width * 1.5, from.distance_to(to))
				if s1 > 0.0 and s2 > 0.0 and s1 < reach and s2 < reach:
					control = middle.lerp(corner, corner_rounding)
					control.y = middle.y
		var corner_points := PackedVector3Array([from])
		if corner_segments > 1:
			for k in range(1, corner_segments):
				var t := float(k) / float(corner_segments)
				var p := from.lerp(control, t).lerp(control.lerp(to, t), t)
				p.y = lerpf(from.y, to.y, t)
				ring.push_back(p)
				corner_points.push_back(p)
		corner_points.push_back(to)
		corners.push_back(corner_points)
	# Heights.
	var center := Vector3.ZERO
	for p in ring:
		center += p
	center /= float(ring.size())
	if ground != null:
		for i in ring.size():
			var h := ground.height_at(ring[i])
			if not is_nan(h):
				ring[i].y = h + ground_offset
		var hc := ground.height_at(center)
		if not is_nan(hc):
			center.y = hc + ground_offset
		for corner_points in corners:
			for i in corner_points.size():
				var h := ground.height_at(corner_points[i])
				if not is_nan(h):
					corner_points[i].y = h + ground_offset
	var inverse := global_transform.affine_inverse()
	var vertices := PackedVector3Array()
	var uvs := PackedVector2Array()
	var normals := PackedVector3Array()
	var indices := PackedInt32Array()
	var to_local := func(p: Vector3) -> Vector3: return inverse * p
	vertices.push_back(to_local.call(center))
	uvs.push_back(Vector2(center.x, center.z) / uv_scale)
	normals.push_back(Vector3.UP)
	for p in ring:
		vertices.push_back(to_local.call(p))
		uvs.push_back(Vector2(p.x, p.z) / uv_scale)
		normals.push_back(Vector3.UP)
	var n := ring.size()
	for i in n:
		var i1 := 1 + i
		var i2 := 1 + (i + 1) % n
		var v0 := ring[i] - center
		var v1 := ring[(i + 1) % n] - center
		# Front faces are clockwise: the face normal is (p2 - p0) x (p1 - p0).
		var face := v1.cross(v0)
		if face.y >= 0.0:
			indices.append_array([0, i1, i2])
		else:
			indices.append_array([0, i2, i1])
	_triangles = indices.size() / 3
	var road := _find_road()
	var fill_material := material
	if fill_material == null and road.has("fill"):
		fill_material = road["fill"]
	_mesh_node.material_override = fill_material
	_build_edges(corners, ground, road)
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_INDEX] = indices
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	_mesh_node.mesh = mesh


# The curb and shoulder to continue round the corners, from the first connected road that has a road profile.
func _find_road() -> Dictionary:
	var result := {"curb_height": curb_height, "curb_width": curb_width, "shoulder": shoulder, "curb": curb_material, "verge": shoulder_material, "uv": 8.0}
	if not match_road:
		return result
	for path in _resolve_paths():
		for child in path.get_children():
			var road_mesh := child as SplineMesh3D
			if road_mesh == null or road_mesh.profile == null:
				continue
			var profile := road_mesh.profile
			if profile.road_curb_height <= 0.0 and profile.road_shoulder <= 0.0:
				continue
			result["curb_height"] = profile.road_curb_height
			result["curb_width"] = profile.road_curb_width
			result["shoulder"] = profile.road_shoulder
			result["uv"] = road_mesh.uv_length
			var mats := road_mesh.materials
			if mats.size() > 0 and mats[0] != null:
				result["fill"] = mats[0]
			if curb_material == null and mats.size() > 1:
				result["curb"] = mats[1]
			if shoulder_material == null and mats.size() > 2:
				result["verge"] = mats[2]
			return result
	return result


# Curbs and shoulders along the rounded corners, as a sweep of the road's edge profile along each corner.
func _build_edges(corners: Array[PackedVector3Array], ground: SplineGround, road: Dictionary) -> void:
	if _edge_node == null:
		_edge_node = get_node_or_null(_EDGE_NAME) as MeshInstance3D
	var ch: float = road["curb_height"]
	var cw: float = road["curb_width"]
	var sh: float = road["shoulder"]
	if ch <= 0.0 and sh <= 0.0:
		if _edge_node != null:
			_edge_node.mesh = null
		return
	if _edge_node == null:
		_edge_node = MeshInstance3D.new()
		_edge_node.name = _EDGE_NAME
		add_child(_edge_node, false, Node.INTERNAL_MODE_BACK)
	_edge_node.cast_shadow = cast_shadow
	# The profile of one side, x running outward from the edge of the asphalt.
	var profile := SplineProfile.new()
	var pts := PackedVector2Array()
	var surfaces := PackedInt32Array()
	var drape := PackedByteArray()
	if ch > 0.0:
		pts.append_array(PackedVector2Array([Vector2(0, 0), Vector2(0, ch), Vector2(cw, ch), Vector2(cw, 0)]))
		drape.append_array(PackedByteArray([0, 0, 0, 0]))
		surfaces.append_array(PackedInt32Array([1, 1, 1]))
	else:
		pts.push_back(Vector2(0, 0))
		drape.push_back(0)
	if sh > 0.0:
		pts.push_back(Vector2((cw if ch > 0.0 else 0.0) + sh, 0))
		drape.push_back(1)
		surfaces.push_back(2)
	profile.points = pts
	profile.edge_surfaces = surfaces
	profile.conform = drape
	var inverse := global_transform.affine_inverse()
	var merged: Array = [SplineSweep.Surface.new(), SplineSweep.Surface.new(), SplineSweep.Surface.new()]
	for corner_points in corners:
		var n := corner_points.size()
		if n < 2:
			continue
		# Walk the corner against the clockwise order: then the outside is on the right, like the road's own profile.
		var frames: Array[Transform3D] = []
		var distances := PackedFloat32Array()
		var travelled := 0.0
		for k in n:
			var index := n - 1 - k
			var here := corner_points[index]
			var before := corner_points[mini(index + 1, n - 1)]
			var after := corner_points[maxi(index - 1, 0)]
			var forward := after - before
			forward.y = 0.0
			if forward.length_squared() < 1e-10:
				forward = Vector3.FORWARD
			forward = forward.normalized()
			var right := forward.cross(Vector3.UP).normalized()
			var basis := Basis(right, Vector3.UP, -forward)
			frames.push_back(Transform3D(inverse.basis * basis, inverse * here))
			if k > 0:
				travelled += here.distance_to(corner_points[index + 1])
			distances.push_back(travelled)
		var built := SplineSweep.sweep(profile, frames, distances, PackedFloat32Array(), PackedFloat32Array(),
			{"uv_scale": Vector2(road["uv"], 1.0), "ground": ground, "to_world": global_transform})
		for id in built.size():
			var surface: SplineSweep.Surface = built[id]
			if surface.indices.is_empty() or id >= merged.size():
				continue
			var target: SplineSweep.Surface = merged[id]
			var base := target.vertices.size()
			target.vertices.append_array(surface.vertices)
			target.normals.append_array(surface.normals)
			target.tangents.append_array(surface.tangents)
			target.uvs.append_array(surface.uvs)
			for index in surface.indices:
				target.indices.push_back(index + base)
	var mesh := ArrayMesh.new()
	for id in merged.size():
		var surface: SplineSweep.Surface = merged[id]
		if surface.indices.is_empty():
			continue
		mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, surface.to_arrays())
		var material_for: Variant = road["curb"] if id == 1 else (road["verge"] if id == 2 else null)
		if material_for != null:
			mesh.surface_set_material(mesh.get_surface_count() - 1, material_for)
	_edge_node.mesh = mesh


## Moves the end of every connected road to [member mouth_distance] from this node and turns it so that the road
## arrives straight at the node. For a [SplinePath3D] the point becomes an Aligned point.
func snap_paths() -> void:
	for path in _resolve_paths():
		var curve := path.curve
		var end := _closest_end(path)
		var index := 0 if end == 0 else curve.point_count - 1
		var inverse := path.global_transform.affine_inverse()
		var here := inverse * global_position
		var current := curve.get_point_position(index)
		var away := current - here
		away.y = 0.0
		if away.length_squared() < 1e-6:
			# No direction yet: use the direction of the next point.
			var neighbor := curve.get_point_position(1 if end == 0 else curve.point_count - 2)
			away = current - neighbor
			away.y = 0.0
			if away.length_squared() < 1e-6:
				continue
		away = away.normalized()
		var local_distance := (inverse.basis * (global_transform.basis.x * mouth_distance)).length()
		var target := here + away * local_distance
		target.y = current.y
		var neighbour_index := 1 if end == 0 else curve.point_count - 2
		var handle_length := minf(local_distance, target.distance_to(curve.get_point_position(neighbour_index))) / 3.0
		if path is SplinePath3D:
			(path as SplinePath3D).set_point_mode(index, SplinePath3D.TangentMode.ALIGNED)
		curve.set_point_position(index, target)
		# The road runs along -away towards the node at the end and along +away at the start; the handle that faces
		# the rest of the road points along away.
		if end == 0:
			curve.set_point_out(index, away * handle_length)
			curve.set_point_in(index, -away * handle_length)
		else:
			curve.set_point_in(index, away * handle_length)
			curve.set_point_out(index, -away * handle_length)
	rebuild()
