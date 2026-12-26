@tool
class_name SplineMesh3D
extends MeshInstance3D
## A mesh that follows a curve: a road with curbs, a fence rail, a pipe or cable, a wall, a river bed.
## Put it below a [Path3D] (or point [member path] at one) and give it a [SplineProfile], the
## cross-section that is swept along the curve. It uses the curve's own points, handles and tilt, so you
## edit the shape with Godot's normal Path3D tools, and anything else that reads the same Path3D
## (a [PathFollow3D], an [AudioShapePlayer], a [SplineIK3D]) sees the same curve.
##
## Long roads stay cheap with [member section_length]: the road is cut into pieces that are culled on
## their own, with a coarser copy used beyond [member lod_distance].
## In the editor the mesh follows the curve while you drag its points.

## The curve to follow. Leave empty to use the parent node when it is a [Path3D].
@export var path: NodePath:
	set(value):
		path = value
		_connect_path()
		queue_rebuild()
## The cross-section. Presets: [method SplineProfile.road], [method SplineProfile.box], [method SplineProfile.pipe],
## [method SplineProfile.wall], [method SplineProfile.flat], [method SplineProfile.trench].
@export var profile: SplineProfile:
	set(value):
		if profile != null and profile.changed.is_connected(queue_rebuild):
			profile.changed.disconnect(queue_rebuild)
		profile = value
		if profile != null:
			profile.changed.connect(queue_rebuild)
		queue_rebuild()
## One material per surface number of the profile.
@export var materials: Array[Material] = []:
	set(value):
		materials = value
		queue_rebuild()
@export_group("Along the curve")
## Distance between two rings of the mesh. Smaller is rounder in curves and costs more triangles.
@export_range(0.05, 100.0, 0.01, "or_greater", "suffix:m") var segment_length := 1.0:
	set(value):
		segment_length = value
		queue_rebuild()
## Build only a part of the curve, from this fraction of its length ...
@export_range(0.0, 1.0, 0.001) var range_start := 0.0:
	set(value):
		range_start = value
		queue_rebuild()
## ... to this fraction.
@export_range(0.0, 1.0, 0.001) var range_end := 1.0:
	set(value):
		range_end = value
		queue_rebuild()
## Scales the profile's width along the curve (the curve runs from 0 at the start to 1 at the end).
@export var width_curve: Curve:
	set(value):
		_replace_resource(width_curve, value)
		width_curve = value
		queue_rebuild()
## Scales the profile's height along the curve.
@export var height_curve: Curve:
	set(value):
		_replace_resource(height_curve, value)
		height_curve = value
		queue_rebuild()
## Shifts the profile: x to the right, y up.
@export var offset := Vector2.ZERO:
	set(value):
		offset = value
		queue_rebuild()
@export_group("Texture")
## Meters of the curve that one repeat of the texture covers.
@export_range(0.05, 1000.0, 0.01, "or_greater", "suffix:m") var uv_length := 4.0:
	set(value):
		uv_length = value
		queue_rebuild()
## How often the texture repeats across the profile.
@export_range(0.01, 100.0, 0.01, "or_greater") var uv_across := 1.0:
	set(value):
		uv_across = value
		queue_rebuild()
@export_group("Sections and detail")
## Cuts the mesh into pieces of this length, each culled on its own. 0 builds one mesh.
@export_range(0.0, 1000.0, 0.5, "or_greater", "suffix:m") var section_length := 0.0:
	set(value):
		section_length = value
		queue_rebuild()
## Beyond this distance a section uses a coarser copy of itself. 0 switches it off. Needs [member section_length].
@export_range(0.0, 2000.0, 1.0, "or_greater", "suffix:m") var lod_distance := 0.0:
	set(value):
		lod_distance = value
		queue_rebuild()
## How much longer the segments of the coarse copy are.
@export_range(1.0, 32.0, 0.5, "or_greater") var lod_segment_factor := 4.0:
	set(value):
		lod_segment_factor = value
		queue_rebuild()
## Sections further away than this are not drawn at all. 0 means always. Needs [member section_length].
@export_range(0.0, 5000.0, 1.0, "or_greater", "suffix:m") var view_distance := 0.0:
	set(value):
		view_distance = value
		queue_rebuild()
@export_group("Collision")
## Adds a StaticBody3D with the shape of the mesh, one per section.
@export var generate_collision := false:
	set(value):
		generate_collision = value
		queue_rebuild()
@export_flags_3d_physics var collision_layer := 1:
	set(value):
		collision_layer = value
		queue_rebuild()
@export_flags_3d_physics var collision_mask := 1:
	set(value):
		collision_mask = value
		queue_rebuild()
## Also builds the collision while editing. Slower when you drag points.
@export var collision_in_editor := false:
	set(value):
		collision_in_editor = value
		queue_rebuild()

const _SECTION_PREFIX := "SplineSection"
const _BODY_PREFIX := "SplineBody"

var _mesh := ArrayMesh.new()
var _queued := false
var _connected_path: Path3D
var _curve_length := 0.0
var _triangles := 0
var _sections := 0


func _init() -> void:
	mesh = _mesh


func _ready() -> void:
	_connect_path()
	rebuild()


func _exit_tree() -> void:
	_disconnect_path()


func _validate_property(property: Dictionary) -> void:
	if property.name in ["mesh", "skin", "skeleton"]:
		property.usage = PROPERTY_USAGE_NONE


func queue_rebuild() -> void:
	if _queued or not is_inside_tree():
		return
	_queued = true
	_flush.call_deferred()


func _flush() -> void:
	_queued = false
	if is_inside_tree():
		rebuild()


## The Path3D that is followed.
func get_path_node() -> Path3D:
	if not path.is_empty():
		return get_node_or_null(path) as Path3D
	return get_parent() as Path3D


func _connect_path() -> void:
	if not is_inside_tree():
		return
	var target := get_path_node()
	if target == _connected_path:
		return
	_disconnect_path()
	_connected_path = target
	if target != null and not target.curve_changed.is_connected(queue_rebuild):
		target.curve_changed.connect(queue_rebuild)


func _disconnect_path() -> void:
	if _connected_path != null and is_instance_valid(_connected_path) and _connected_path.curve_changed.is_connected(queue_rebuild):
		_connected_path.curve_changed.disconnect(queue_rebuild)
	_connected_path = null


func _replace_resource(old: Resource, new: Resource) -> void:
	if old != null and old.changed.is_connected(queue_rebuild):
		old.changed.disconnect(queue_rebuild)
	if new != null and not new.changed.is_connected(queue_rebuild):
		new.changed.connect(queue_rebuild)


## Length of the curve that was followed at the last rebuild, in meters.
func get_curve_length() -> float:
	return _curve_length


## Number of triangles of the finest level at the last rebuild.
func get_triangle_count() -> int:
	return _triangles


## Number of sections at the last rebuild (1 when [member section_length] is 0).
func get_section_count() -> int:
	return _sections


func rebuild() -> void:
	_connect_path()
	_clear()
	_curve_length = 0.0
	_triangles = 0
	_sections = 0
	var source := get_path_node()
	if source == null or source.curve == null or profile == null:
		return
	var curve := source.curve
	var length := curve.get_baked_length()
	if length <= 0.001 or curve.point_count < 2:
		return
	_curve_length = length
	var from_offset := length * minf(range_start, range_end)
	var to_offset := length * maxf(range_start, range_end)
	if to_offset - from_offset < 0.001:
		return
	var space := global_transform.affine_inverse() * source.global_transform
	var whole := is_equal_approx(from_offset, 0.0) and is_equal_approx(to_offset, length)
	var closed_loop := curve.closed and whole and section_length <= 0.0

	if section_length <= 0.0:
		_sections = 1
		var built := _build_range(curve, space, from_offset, to_offset, length, segment_length, closed_loop)
		_triangles = _add_surfaces(_mesh, built, true)
		_make_collision(0, built)
		return

	var count := maxi(1, ceili((to_offset - from_offset) / section_length))
	_sections = count
	var fine_triangles := 0
	for i in count:
		var a := from_offset + (to_offset - from_offset) * float(i) / float(count)
		var b := from_offset + (to_offset - from_offset) * float(i + 1) / float(count)
		var fine := _build_range(curve, space, a, b, length, segment_length, false)
		var fine_mesh := ArrayMesh.new()
		fine_triangles += _add_surfaces(fine_mesh, fine, true)
		var fine_node := _make_section("%s%dA" % [_SECTION_PREFIX, i], fine_mesh)
		fine_node.visibility_range_end = lod_distance if lod_distance > 0.0 else view_distance
		if lod_distance > 0.0:
			var coarse := _build_range(curve, space, a, b, length, segment_length * lod_segment_factor, false)
			var coarse_mesh := ArrayMesh.new()
			_add_surfaces(coarse_mesh, coarse, false)
			var coarse_node := _make_section("%s%dB" % [_SECTION_PREFIX, i], coarse_mesh)
			coarse_node.visibility_range_begin = lod_distance
			coarse_node.visibility_range_end = view_distance
		_make_collision(i, fine)
	_triangles = fine_triangles


## Builds the whole mesh once, at the finest level, as one mesh (to save it as a resource, or to bake a road for export).
func bake_mesh() -> ArrayMesh:
	var result := ArrayMesh.new()
	var source := get_path_node()
	if source == null or source.curve == null or profile == null:
		return result
	var curve := source.curve
	var length := curve.get_baked_length()
	if length <= 0.001:
		return result
	var space := global_transform.affine_inverse() * source.global_transform
	var built := _build_range(curve, space, 0.0, length, length, segment_length, curve.closed)
	_add_surfaces(result, built, true)
	return result


func _clear() -> void:
	_mesh.clear_surfaces()
	for child in get_children(true):
		if child.name.begins_with(_SECTION_PREFIX) or child.name.begins_with(_BODY_PREFIX):
			remove_child(child)
			child.queue_free()


# The surfaces of one range of the curve (an Array of SplineSweep.Surface, one per surface number).
func _build_range(curve: Curve3D, space: Transform3D, from_offset: float, to_offset: float, length: float, step: float, closed_loop: bool) -> Array:
	var span := to_offset - from_offset
	var segments := maxi(1, ceili(span / maxf(step, 0.01)))
	var rings := segments if closed_loop else segments + 1
	var frames: Array[Transform3D] = []
	var distances := PackedFloat32Array()
	var width_scale := PackedFloat32Array()
	var height_scale := PackedFloat32Array()
	for i in rings:
		var o := from_offset + span * float(i) / float(segments)
		# A closed curve's end is its start: sample just inside so that the rotation is defined there.
		var frame := curve.sample_baked_with_rotation(minf(o, length - 0.0005), true, true)
		frames.push_back(space * frame)
		distances.push_back(o)
		if width_curve != null:
			width_scale.push_back(width_curve.sample_baked(o / length))
		if height_curve != null:
			height_scale.push_back(height_curve.sample_baked(o / length))
	var settings := {
		"closed_loop": closed_loop,
		"uv_scale": Vector2(uv_length, uv_across),
		"offset": offset,
	}
	return SplineSweep.sweep(profile, frames, distances, width_scale, height_scale, settings)


# Adds the non-empty surfaces to the mesh; returns the number of triangles.
func _add_surfaces(target: ArrayMesh, surfaces: Array, with_materials: bool) -> int:
	var triangles := 0
	for id in surfaces.size():
		var surface: SplineSweep.Surface = surfaces[id]
		if surface.indices.is_empty():
			continue
		target.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, surface.to_arrays())
		var slot := target.get_surface_count() - 1
		if with_materials and id < materials.size() and materials[id] != null:
			target.surface_set_material(slot, materials[id])
		elif not with_materials and id < materials.size() and materials[id] != null:
			target.surface_set_material(slot, materials[id])
		triangles += surface.indices.size() / 3
	return triangles


func _make_section(section_name: String, section_mesh: ArrayMesh) -> MeshInstance3D:
	var node := MeshInstance3D.new()
	node.name = section_name
	node.mesh = section_mesh
	node.cast_shadow = cast_shadow
	node.layers = layers
	node.gi_mode = gi_mode
	add_child(node, false, Node.INTERNAL_MODE_BACK)
	return node


func _make_collision(section: int, surfaces: Array) -> void:
	if not generate_collision or surfaces.is_empty():
		return
	if Engine.is_editor_hint() and not collision_in_editor:
		return
	var faces := PackedVector3Array()
	for surface: SplineSweep.Surface in surfaces:
		for idx in surface.indices:
			faces.push_back(surface.vertices[idx])
	if faces.is_empty():
		return
	var body := StaticBody3D.new()
	body.name = "%s%d" % [_BODY_PREFIX, section]
	body.collision_layer = collision_layer
	body.collision_mask = collision_mask
	var shape := ConcavePolygonShape3D.new()
	shape.set_faces(faces)
	var owner_shape := CollisionShape3D.new()
	owner_shape.shape = shape
	body.add_child(owner_shape)
	add_child(body, false, Node.INTERNAL_MODE_BACK)
