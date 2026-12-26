@tool
class_name SplineMesh3D
extends MeshInstance3D
## A mesh that follows a curve: a road with curbs, a fence rail, a pipe or cable, a wall, a river bed.
## Put it below a [Path3D] (or point [member path] at one) and give it a [SplineProfile], the
## cross-section that is swept along the curve. It uses the curve's own points, handles and tilt, so you
## edit the shape with Godot's normal Path3D tools, and anything else that reads the same Path3D
## (a [PathFollow3D], an [AudioShapePlayer], a [SplineIK3D]) sees the same curve.
##
## Long roads stay cheap on their own: the road is cut into pieces that are culled on their own, and far away
## one coarse mesh covers several pieces ([member auto_detail] picks the lengths; set them yourself to override).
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
@export_group("Ground")
## How the mesh finds the ground. NONE keeps the curve's own height. RAYCAST asks the physics world (the terrain needs a
## collider). METHOD asks [member ground_node], which needs a method get_height_at(world_position) -> float (BBTerrain has one).
## The ring centers follow the ground, and profile points marked [member SplineProfile.conform] (the shoulder of
## [method SplineProfile.road]) are draped onto it.
@export var ground_mode := SplineGround.Mode.NONE:
	set(value):
		ground_mode = value
		queue_rebuild()
@export_flags_3d_physics var ground_mask := 1:
	set(value):
		ground_mask = value
		queue_rebuild()
## The node that answers get_height_at() for [constant SplineGround.Mode.METHOD].
@export var ground_node: NodePath:
	set(value):
		ground_node = value
		queue_rebuild()
## Height of the center line above the ground.
@export_range(-5.0, 5.0, 0.001, "or_greater", "or_less", "suffix:m") var ground_offset := 0.05:
	set(value):
		ground_offset = value
		queue_rebuild()
## Averages the ground height over this length, so the road does not follow every bump (and is cheaper to drive).
@export_range(0.0, 100.0, 0.1, "or_greater", "suffix:m") var ground_smoothing := 4.0:
	set(value):
		ground_smoothing = value
		queue_rebuild()
## How far the road may cut into a hill when it is smoothed. Larger values give a straighter road and cut deeper
## into crests, 0 keeps the road on top of every bump.
@export_range(0.0, 5.0, 0.01, "or_greater", "suffix:m") var ground_cut := 0.15:
	set(value):
		ground_cut = value
		queue_rebuild()
## How much the road tilts across with a hillside, so that it lies on a slope instead of cutting into it. 0 keeps the
## curve's own tilt, 1 follows the ground across the profile's width.
@export_range(0.0, 1.0, 0.01) var ground_bank := 1.0:
	set(value):
		ground_bank = value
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
## Chooses the section length, the distance of the coarse copy and the size of its chunks by itself from the length
## of the road (a road under 200 m stays one mesh). Values you set below win. Switch it off to get exactly what the
## numbers say, where 0 means "off".
@export var auto_detail := true:
	set(value):
		auto_detail = value
		queue_rebuild()
## Cuts the mesh into pieces of this length, each culled on its own. 0 is automatic (or one mesh without [member auto_detail]).
@export_range(0.0, 1000.0, 0.5, "or_greater", "suffix:m") var section_length := 0.0:
	set(value):
		section_length = value
		queue_rebuild()
## Beyond this distance a coarse copy is drawn instead of the sections. 0 is automatic (or off without [member auto_detail]).
@export_range(0.0, 2000.0, 1.0, "or_greater", "suffix:m") var lod_distance := 0.0:
	set(value):
		lod_distance = value
		queue_rebuild()
## How much longer the segments of the coarse copy are.
@export_range(1.0, 32.0, 0.5, "or_greater") var lod_segment_factor := 4.0:
	set(value):
		lod_segment_factor = value
		queue_rebuild()
## Length of one coarse chunk, which replaces several sections at once so that far away detail also needs few draws.
## 0 is automatic: eight sections.
@export_range(0.0, 5000.0, 1.0, "or_greater", "suffix:m") var lod_chunk_length := 0.0:
	set(value):
		lod_chunk_length = value
		queue_rebuild()
## Whether the coarse far copies cast shadows. Off by default: far shadows are usually beyond the sun's shadow range
## anyway, and each shadow cascade draws every piece again.
@export var lod_cast_shadow := false:
	set(value):
		lod_cast_shadow = value
		queue_rebuild()
## Sections further away than this are not drawn at all. 0 means always.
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

# The ground under the curve, sampled once per rebuild: world heights at even distances, so that sections and
# coarse copies all see the same (smoothed) road height.
var _ground: SplineGround
var _ground_heights := PackedFloat32Array()
var _ground_rolls := PackedFloat32Array()
var _ground_from := 0.0
var _ground_step := 1.0

const _AUTO_MIN_LENGTH := 200.0
const _AUTO_SECTION := 50.0
const _AUTO_LOD_DISTANCE := 150.0
const _LOD_HYSTERESIS := 4.0
const _SECTION_PREFIX := "SplineSection"
const _BODY_PREFIX := "SplineBody"

var _mesh := ArrayMesh.new()
var _queued := false
var _connected_path: Path3D
var _curve_length := 0.0
var _triangles := 0
var _sections := 0
var _chunks: Array[LodChunk] = []
var _camera_position := Vector3.INF
var _lod_distance_used := 0.0
var _width_source: SplinePath3D


## One far-away mesh that replaces several finer sections.
class LodChunk:
	var coarse: MeshInstance3D
	var fines: Array[MeshInstance3D] = []
	var bounds: AABB
	var is_coarse := false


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


## The frame of the road surface at [param offset] meters along the curve, in this node's space: origin on the road
## center, x to the right, y up, -z forward. It includes the ground (height, pitch and banking) as of the last
## rebuild, so a skid mark, a car or a sign placed with it lies exactly on the mesh.
func sample_frame(offset_along: float) -> Transform3D:
	var source := get_path_node()
	if source == null or source.curve == null:
		return Transform3D.IDENTITY
	var curve := source.curve
	var o := clampf(offset_along, 0.0, maxf(curve.get_baked_length() - 0.0005, 0.0))
	var space := global_transform.affine_inverse() * source.global_transform
	var frame := space * curve.sample_baked_with_rotation(o, true, true)
	if _ground != null:
		var frames: Array[Transform3D] = [frame]
		frames = _lay_on_ground(frames, PackedFloat32Array([o]))
		return frames[0]
	return frame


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
	_width_source = source as SplinePath3D
	var length := curve.get_baked_length()
	if length <= 0.001 or curve.point_count < 2:
		return
	_curve_length = length
	var from_offset := length * minf(range_start, range_end)
	var to_offset := length * maxf(range_start, range_end)
	if to_offset - from_offset < 0.001:
		return
	var space := global_transform.affine_inverse() * source.global_transform
	_prepare_ground(source, from_offset, to_offset, length)
	var whole := is_equal_approx(from_offset, 0.0) and is_equal_approx(to_offset, length)
	var span := to_offset - from_offset
	var sec_len := section_length
	var lod_dist := lod_distance
	if auto_detail and span > _AUTO_MIN_LENGTH:
		if sec_len <= 0.0:
			sec_len = _AUTO_SECTION
		if lod_dist <= 0.0:
			lod_dist = _AUTO_LOD_DISTANCE
	var closed_loop := curve.closed and whole and sec_len <= 0.0

	if sec_len <= 0.0:
		_sections = 1
		var built := _build_range(curve, space, from_offset, to_offset, length, segment_length, closed_loop)
		_triangles = _add_surfaces(_mesh, built, true)
		_make_collision(0, built)
		return

	var count := maxi(1, ceili(span / sec_len))
	_sections = count
	var group := 1
	if lod_dist > 0.0:
		var chunk_len := lod_chunk_length if lod_chunk_length > 0.0 else sec_len * 8.0
		group = maxi(1, roundi(chunk_len / (span / float(count))))
	var fine_triangles := 0
	var chunk: LodChunk = null
	for i in count:
		var a := from_offset + span * float(i) / float(count)
		var b := from_offset + span * float(i + 1) / float(count)
		var fine := _build_range(curve, space, a, b, length, segment_length, false)
		var fine_mesh := ArrayMesh.new()
		fine_triangles += _add_surfaces(fine_mesh, fine, true)
		var fine_node := _make_section("%s%dA" % [_SECTION_PREFIX, i], fine_mesh)
		if lod_dist > 0.0:
			if i % group == 0:
				chunk = LodChunk.new()
				var last := mini(i + group, count)
				var end_offset := from_offset + span * float(last) / float(count)
				var coarse := _build_range(curve, space, a, end_offset, length, segment_length * lod_segment_factor, false)
				var coarse_mesh := ArrayMesh.new()
				_add_surfaces(coarse_mesh, coarse, false)
				chunk.coarse = _make_section("%s%dB" % [_SECTION_PREFIX, i / group], coarse_mesh)
				chunk.coarse.visible = false
				if not lod_cast_shadow:
					chunk.coarse.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
				if view_distance > 0.0:
					chunk.coarse.visibility_range_end = view_distance
				chunk.bounds = coarse_mesh.get_aabb().grow(1.0)
				_chunks.push_back(chunk)
			chunk.fines.push_back(fine_node)
		if view_distance > 0.0:
			fine_node.visibility_range_end = view_distance
		_make_collision(i, fine)
	_triangles = fine_triangles
	_lod_distance_used = lod_dist
	_update_lod(true)
	set_process(not _chunks.is_empty())


func _process(_delta: float) -> void:
	_update_lod(false)


## Switches the chunks between their fine sections and the coarse copy for a camera at [param camera_world]. This
## happens by itself every frame with the current 3D camera; call it yourself for another viewer.
func update_lod(camera_world: Vector3) -> void:
	_camera_position = to_local(camera_world)
	_apply_lod()


func _update_lod(force: bool) -> void:
	if _chunks.is_empty():
		return
	var camera := get_viewport().get_camera_3d() if is_inside_tree() else null
	if camera == null:
		# No camera (the editor): show the fine sections.
		_camera_position = Vector3.INF
		_apply_lod()
		return
	var local := to_local(camera.global_position)
	if not force and _camera_position.is_finite() and _camera_position.distance_squared_to(local) < 1.0:
		return
	_camera_position = local
	_apply_lod()


func _apply_lod() -> void:
	for chunk in _chunks:
		var coarse := false
		if _camera_position.is_finite():
			var closest := Vector3(
				clampf(_camera_position.x, chunk.bounds.position.x, chunk.bounds.end.x),
				clampf(_camera_position.y, chunk.bounds.position.y, chunk.bounds.end.y),
				clampf(_camera_position.z, chunk.bounds.position.z, chunk.bounds.end.z))
			var threshold := _lod_distance_used - (_LOD_HYSTERESIS if chunk.is_coarse else 0.0)
			coarse = _camera_position.distance_to(closest) > threshold
		if coarse == chunk.is_coarse and chunk.coarse.visible == coarse:
			continue
		chunk.is_coarse = coarse
		chunk.coarse.visible = coarse
		for node in chunk.fines:
			node.visible = not coarse


## Number of coarse chunks at the last rebuild (0 without detail levels).
func get_lod_chunk_count() -> int:
	return _chunks.size()


## Number of chunks that currently show their coarse copy.
func get_coarse_chunk_count() -> int:
	var n := 0
	for chunk in _chunks:
		if chunk.is_coarse:
			n += 1
	return n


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
	_prepare_ground(source, 0.0, length, length)
	var built := _build_range(curve, space, 0.0, length, length, segment_length, curve.closed)
	_add_surfaces(result, built, true)
	return result


func _prepare_ground(source: Path3D, from_offset: float, to_offset: float, length: float) -> void:
	_ground = null
	_ground_heights = PackedFloat32Array()
	_ground_rolls = PackedFloat32Array()
	if ground_mode == SplineGround.Mode.NONE:
		return
	var node: Node = get_node_or_null(ground_node) if not ground_node.is_empty() else null
	_ground = SplineGround.make(self, ground_mode, ground_mask, node)
	if not _ground.is_active():
		_ground = null
		return
	var curve := source.curve
	_ground_from = from_offset
	_ground_step = clampf(segment_length, 0.25, 4.0)
	var samples := maxi(2, ceili((to_offset - from_offset) / _ground_step) + 1)
	var half_width := _profile_half_width()
	var raw := PackedFloat32Array()
	var side_slope := PackedFloat32Array()
	var valid := 0
	for i in samples:
		var o := minf(from_offset + _ground_step * i, length - 0.0005)
		var frame := curve.sample_baked_with_rotation(o, true, true)
		var world := source.global_transform * frame.origin
		var h := _ground.height_at(world)
		var slope := 0.0
		if not is_nan(h) and half_width > 0.0 and ground_bank > 0.0:
			var side := (source.global_transform.basis * frame.basis.x).normalized() * half_width
			var h_right := _ground.height_at(world + side)
			var h_left := _ground.height_at(world - side)
			if not (is_nan(h_right) or is_nan(h_left)):
				# The plane through the two edge heights; the center is at least as high as the ground there.
				slope = (h_left - h_right) / (2.0 * half_width)
				h = maxf(h, (h_left + h_right) * 0.5)
		raw.push_back(h)
		side_slope.push_back(slope)
		if not is_nan(h):
			valid += 1
	if valid == 0:
		_ground = null
		return
	# Fill gaps with the nearest known height, then average.
	var last := NAN
	for i in samples:
		if is_nan(raw[i]):
			if not is_nan(last):
				raw[i] = last
		else:
			last = raw[i]
	last = NAN
	for i in range(samples - 1, -1, -1):
		if is_nan(raw[i]):
			raw[i] = last
		else:
			last = raw[i]
	var radius := int(round(ground_smoothing / _ground_step * 0.5))
	for i in samples:
		var total := 0.0
		var roll_total := 0.0
		var n := 0
		for j in range(maxi(i - radius, 0), mini(i + radius, samples - 1) + 1):
			total += raw[j]
			roll_total += side_slope[j]
			n += 1
		_ground_heights.push_back(maxf(total / float(n), raw[i] - ground_cut) + ground_offset)
		_ground_rolls.push_back(atan(roll_total / float(n)) * ground_bank)


# Half of the profile's width, without the draped shoulder points.
## Half of the width of the profile, in meters (what the width handles of a [SplinePath3D] are drawn against).
func get_half_width() -> float:
	return _profile_half_width()


func _profile_half_width() -> float:
	if profile == null:
		return 0.0
	var widest := 0.0
	for i in profile.points.size():
		if not profile.is_conform(i):
			widest = maxf(widest, absf(profile.points[i].x + offset.x))
	return widest


# World height of the road center at the offset along the curve (NAN without ground).
func _road_height(o: float) -> float:
	if _ground_heights.is_empty():
		return NAN
	var f := clampf((o - _ground_from) / _ground_step, 0.0, float(_ground_heights.size() - 1))
	var i := mini(int(f), _ground_heights.size() - 2)
	return lerpf(_ground_heights[i], _ground_heights[i + 1], f - i)


# Tilt of the road across, in radians (positive: the left side is higher).
func _road_roll(o: float) -> float:
	if _ground_rolls.is_empty():
		return 0.0
	var f := clampf((o - _ground_from) / _ground_step, 0.0, float(_ground_rolls.size() - 1))
	var i := mini(int(f), _ground_rolls.size() - 2)
	return lerpf(_ground_rolls[i], _ground_rolls[i + 1], f - i)


func _clear() -> void:
	_mesh.clear_surfaces()
	_chunks.clear()
	set_process(false)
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
		if width_curve != null or _width_source != null:
			var factor := 1.0
			if width_curve != null:
				factor *= width_curve.sample_baked(o / length)
			if _width_source != null:
				factor *= _width_source.get_width_scale(o)
			width_scale.push_back(factor)
		if height_curve != null:
			height_scale.push_back(height_curve.sample_baked(o / length))
	if _ground != null:
		frames = _lay_on_ground(frames, distances)
	var settings := {
		"closed_loop": closed_loop,
		"uv_scale": Vector2(uv_length, uv_across),
		"offset": offset,
		"ground": _ground,
		"to_world": global_transform,
	}
	return SplineSweep.sweep(profile, frames, distances, width_scale, height_scale, settings)


# Moves every ring to the ground height and turns it so that it keeps pointing along the new path (the banking of
# the curve's own tilt stays).
func _lay_on_ground(frames: Array[Transform3D], distances: PackedFloat32Array) -> Array[Transform3D]:
	var from_local := global_transform.affine_inverse()
	var moved: Array[Vector3] = []
	for i in frames.size():
		var world := global_transform * frames[i].origin
		var h := _road_height(distances[i])
		if not is_nan(h):
			world.y = h
		moved.push_back(from_local * world)
	var result: Array[Transform3D] = []
	for i in frames.size():
		var old := frames[i]
		var old_forward := -old.basis.z
		var flat := Vector3(old_forward.x, 0.0, old_forward.z)
		if flat.length_squared() < 1e-8:
			result.push_back(Transform3D(old.basis, moved[i]))
			continue
		# The pitch comes from the ground height itself, so that two sections agree at their shared ring.
		var h0 := _road_height(distances[i] - 0.5)
		var h1 := _road_height(distances[i] + 0.5)
		var slope := 0.0 if (is_nan(h0) or is_nan(h1)) else (h1 - h0)
		var forward := (flat.normalized() + Vector3.UP * slope).normalized()
		var right := forward.cross(old.basis.y).normalized()
		var up := right.cross(forward).normalized()
		if ground_bank > 0.0:
			# Roll about the forward axis: positive roll lifts the left side.
			var roll := _road_roll(distances[i])
			right = right.rotated(forward, roll)
			up = up.rotated(forward, roll)
		result.push_back(Transform3D(Basis(right, up, -forward), moved[i]))
	return result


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
