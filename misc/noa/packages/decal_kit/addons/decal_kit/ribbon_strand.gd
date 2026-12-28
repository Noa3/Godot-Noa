@tool
class_name RibbonStrand
extends RefCounted
## One unbroken ribbon on the ground, built while something drives, and cheap while it grows.
##
## Points are added one after another ([method add_point]). A piece of the curve is final as soon as two more
## points exist after it; its rows of vertices are then appended to a buffer and never computed again. When the buffer
## is long enough it becomes a section: a mesh that is built once and then left alone. Only the short piece in front
## (the head: a few rows up to the current position, see [method set_tip]) is rebuilt every time. So a ribbon of
## a thousand meters costs the same per frame as one of ten. Two sections share their edge row, so there is no
## gap and no overlap between them, and the texture runs on without a jump.
##
## The meshes are children of [member container]. Call [method update] now and then to fade old sections.

class Section:
	extends RefCounted
	var node: MeshInstance3D
	var mesh: ArrayMesh
	var data: RibbonBuilder.Data
	var material: ShaderMaterial
	var born := 0.0
	## Time at which the budget started to remove this section (0 = not removed).
	var dying := 0.0
	var fade := 1.0

var style: RibbonStyle
var container: Node3D
## Callable(point: Vector3) -> Dictionary with "position" and "normal" of the ground below the point.
var ground: Callable
var sections: Array[Section] = []
## The ribbon fades in over the first meters, unless it continues another one (same texture, no fade).
var fade_in := true
var finished := false

var _points := PackedVector3Array()
var _widths := PackedFloat32Array()
var _strengths := PackedFloat32Array()
var _skids := PackedFloat32Array()
var _raised := PackedFloat32Array()
var _dists := PackedFloat32Array()
var _curvature := PackedFloat32Array()
var _dist_start := 0.0
var _committed: RibbonBuilder.Data
var _final_segments := 0
var _has_tip := false
var _tip_point := Vector3.ZERO
var _tip_attr := Vector4.ZERO
var _head: Section
# The rows that are final but not yet a section of their own: a mesh that is rebuilt only when a segment is added.
var _settled: Section
var _settled_rows := 0
var _material: ShaderMaterial
var _rows_per_section := 24
var _subdivisions := 2
var _origin_pending := true
var _last_tip_built := Vector3(1e20, 0.0, 0.0)
## The head is rebuilt when the tip has moved this far (meters), not at every tick.
var head_step := 0.2
var _end_dist := 0.0
var _time := 0.0


func _init(p_style: RibbonStyle, p_container: Node3D, p_ground: Callable, start_distance: float = 0.0, continues: bool = false) -> void:
	style = p_style
	container = p_container
	ground = p_ground
	_dist_start = start_distance
	fade_in = not continues
	_committed = RibbonBuilder.Data.new(style.cross_segments)
	_material = RibbonMaterial.make(style)
	# Rows at most 0.25 m apart.
	_subdivisions = maxi(1, int(ceil(style.sample_spacing / 0.25)))
	_rows_per_section = 16


## The world was moved by [param offset] (a floating origin): the points and the meshes that are still
## rebuilt go with it. The finished sections are nodes in the container, which moves with the world.
func shift_world(offset: Vector3) -> void:
	for i in _points.size():
		_points[i] += offset
	_tip_point += offset
	_last_tip_built += offset
	var shifted := {}
	var all_meshes: Array = [_committed]
	for section in sections:
		all_meshes.append(section.data)
	if _head != null:
		all_meshes.append(_head.data)
	if _settled != null:
		all_meshes.append(_settled.data)
	for mesh_data in all_meshes:
		if mesh_data != null and not shifted.has(mesh_data.get_instance_id()):
			shifted[mesh_data.get_instance_id()] = true
			mesh_data.origin += offset


func get_point_count() -> int:
	return _points.size()


## Meters travelled up to the last point.
func get_length() -> float:
	return _dists[_dists.size() - 1] - _dist_start if not _dists.is_empty() else 0.0


## The distance the next strand has to start at, so that the texture runs on.
func get_end_distance() -> float:
	return _dists[_dists.size() - 1] if not _dists.is_empty() else _dist_start


func get_last_point() -> Vector3:
	return _points[_points.size() - 1] if not _points.is_empty() else Vector3.ZERO


func get_dying_count() -> int:
	var count := 0
	for section in sections:
		if section.dying > 0.0:
			count += 1
	return count


func get_section_count() -> int:
	return sections.size() + (1 if _head != null and _head.node != null else 0) + (1 if _settled != null and _settled.node != null else 0)


## Add a point of the path. [param width] in meters, [param strength] 0..1, [param skid] 0..1, [param raised] 0..1.
func add_point(point: Vector3, width: float, strength: float = 1.0, skid: float = 0.0, raised: float = 0.0, now: float = 0.0) -> void:
	_time = now
	var distance := _dist_start
	if not _points.is_empty():
		distance = _dists[_dists.size() - 1] + point.distance_to(_points[_points.size() - 1])
	_points.append(point)
	_widths.append(width)
	_strengths.append(strength)
	_skids.append(skid)
	_raised.append(raised)
	_dists.append(distance)
	_has_tip = false
	_commit()


## The current end of the path (not a fixed point yet): the head of the ribbon reaches up to here.
func set_tip(point: Vector3, width: float, strength: float, skid: float, raised: float, now: float = 0.0) -> void:
	_time = now
	_tip_point = point
	_tip_attr = Vector4(width, strength, skid, raised)
	_has_tip = not _points.is_empty() and point.distance_squared_to(_points[_points.size() - 1]) > 1e-6
	if _head != null and point.distance_squared_to(_last_tip_built) < head_step * head_step:
		return
	_rebuild_head()


## Close the ribbon: the rest of the curve becomes final, the end fades out over [member RibbonStyle.fade_out_length].
func finish(now: float = 0.0, fade_end: bool = true) -> void:
	if finished:
		return
	_time = now
	finished = true
	_has_tip = false
	if _points.size() < 2:
		_clear_head()
		return
	var segments := _points.size() - 1
	while _final_segments < segments:
		_emit_segment(_final_segments)
		_final_segments += 1
	# The last row, exactly at the last point.
	_emit_row(segments - 1, 1.0)
	_end_dist = _dists[_dists.size() - 1]
	if fade_end and style.fade_out_length > 0.0:
		var fade_length := style.fade_out_length
		var end_dist := _end_dist
		var fade := func(d: float) -> float: return smoothstep(0.0, 1.0, clampf((end_dist - d) / fade_length, 0.0, 1.0))
		_committed.fade_alpha(fade)
		for section in sections:
			if section.data.dists[section.data.rows - 1] >= end_dist - fade_length:
				section.data.fade_alpha(fade)
				_build_mesh(section)
	_freeze()
	_clear_head()


## Fade old sections by [member RibbonStyle.lifetime] and remove the faded ones. [param now] in seconds.
## Returns true while the strand still has something to show.
func update(now: float) -> bool:
	_time = now
	var lifetime := style.lifetime
	var index := 0
	while index < sections.size():
		var section := sections[index]
		var f := 1.0
		if lifetime > 0.0:
			var age := now - section.born
			f = clampf((lifetime - age) / maxf(style.fade_out, 0.01), 0.0, 1.0)
		if section.dying > 0.0:
			f = minf(f, clampf(1.0 - (now - section.dying) / 1.0, 0.0, 1.0))
		if f <= 0.0:
			_free_section(section)
			sections.remove_at(index)
			continue
		if absf(f - section.fade) > 0.004:
			section.fade = f
			section.material.set_shader_parameter(&"fade", f)
		index += 1
	return not sections.is_empty() or (_head != null and _head.node != null) or not finished


## Start to remove the oldest section (it fades out in a second). Returns false when there is none left to remove.
func drop_oldest(now: float) -> bool:
	for section in sections:
		if section.dying <= 0.0:
			section.dying = maxf(now, 0.001)
			return true
	return false


func set_wetness(value: float) -> void:
	_material.set_shader_parameter(&"wet", value)
	if _head != null:
		_head.material.set_shader_parameter(&"wet", value)
	if _settled != null:
		_settled.material.set_shader_parameter(&"wet", value)
	for section in sections:
		section.material.set_shader_parameter(&"wet", value)


## Remove all meshes.
func free_all() -> void:
	for section in sections:
		_free_section(section)
	sections.clear()
	_clear_head()


# --- inside ------------------------------------------------------------------------------

func _point(index: int) -> Vector3:
	var count := _points.size() + (1 if _has_tip else 0)
	if index < 0:
		return 2.0 * _points[0] - _point(1) if count > 1 else _points[0]
	if index >= count:
		return 2.0 * _point(count - 1) - _point(count - 2) if count > 1 else _point(count - 1)
	return _points[index] if index < _points.size() else _tip_point


func _attr(index: int) -> Vector4:
	var count := _points.size() + (1 if _has_tip else 0)
	index = clampi(index, 0, count - 1)
	if index < _points.size():
		return Vector4(_widths[index], _strengths[index], _skids[index], _raised[index])
	return _tip_attr


func _dist(index: int) -> float:
	if index < _points.size():
		return _dists[index]
	return _dists[_dists.size() - 1] + _tip_point.distance_to(_points[_points.size() - 1])


func _commit() -> void:
	# A segment is final when two points follow it.
	while _final_segments + 2 <= _points.size() - 1:
		_emit_segment(_final_segments)
		_final_segments += 1
		if _committed.rows >= _rows_per_section:
			_freeze_at(_final_segments)
	_rebuild_head()


func _emit_segment(segment: int, target: RibbonBuilder.Data = null) -> void:
	for k in range(_subdivisions):
		_emit_row(segment, float(k) / _subdivisions, target)


func _emit_row(segment: int, t: float, target: RibbonBuilder.Data = null) -> void:
	if target == null and _origin_pending:
		_committed.origin = _point(_final_segments)
		_origin_pending = false
	var data := target if target != null else _committed
	var p0 := _point(segment - 1)
	var p1 := _point(segment)
	var p2 := _point(segment + 1)
	var p3 := _point(segment + 2)
	var a1 := _attr(segment)
	var a2 := _attr(segment + 1)
	var dist := lerpf(_dist(segment), _dist(segment + 1), t)
	var width := lerpf(a1.x, a2.x, t)
	var bend := RibbonBuilder.curvature(p0, p1, p2)
	if t > 0.01:
		bend = lerpf(bend, RibbonBuilder.curvature(p1, p2, p3), t)
	var half := RibbonBuilder.limit_width(width * 0.5, bend)
	var strength := lerpf(a1.y, a2.y, t)
	if fade_in and style.fade_in_length > 0.0:
		strength *= smoothstep(0.0, 1.0, clampf((dist - _dist_start) / style.fade_in_length, 0.0, 1.0))
	RibbonBuilder.add_row(data, p0, p1, p2, p3, t, dist, half, style.tile_length, strength, lerpf(a1.z, a2.z, t), lerpf(a1.w, a2.w, t), ground, style.ground_per_vertex)


func _rebuild_head() -> void:
	var count := _points.size() + (1 if _has_tip else 0)
	if count < 2 or finished:
		return
	if _origin_pending:
		_committed.origin = _point(_final_segments)
		_origin_pending = false
	_last_tip_built = _tip_point
	# Settled part: the final rows since the last section. Rebuilt only when it has grown.
	# (not at every segment: until then the tip piece also shows the newest settled rows)
	if _committed.rows >= 2 and _committed.rows - _settled_rows >= 4 * _subdivisions:
		if _settled == null:
			_settled = _new_section()
		_settled.data = _committed
		_build_mesh(_settled)
		_settled_rows = _committed.rows
	# The tip: the last settled row, then the rows of the unfinished segments up to the tip. Rebuilt at every step.
	var tip := RibbonBuilder.Data.new(style.cross_segments)
	tip.origin = _committed.origin
	# The tip piece starts at the last row that the settled mesh shows.
	var from_row := maxi(_settled_rows - 1, 0) if _settled != null else 0
	if _committed.rows >= 1:
		tip.append_row_from(_committed, from_row)
		for row in range(from_row + 1, _committed.rows):
			tip.append_row_from(_committed, row)
	# The unfinished segments: straight pieces between the points (they are replaced by the smooth curve when final).
	for segment in range(_final_segments, count - 1):
		_emit_row(segment, 0.0, tip)
	_emit_row(count - 2, 1.0, tip)
	if tip.rows < 2:
		return
	if _head == null:
		_head = _new_section()
	_head.data = tip
	_build_mesh(_head)


func _new_section() -> Section:
	var section := Section.new()
	section.material = _material.duplicate()
	section.mesh = ArrayMesh.new()
	section.node = _make_node(section)
	return section


func _freeze() -> void:
	# The rows in the buffer are the finished section (the head is rebuilt from nothing afterwards).
	if _committed.rows < 2:
		_committed.clear()
		return
	var section := Section.new()
	section.data = _committed
	section.material = _material.duplicate()
	section.mesh = ArrayMesh.new()
	section.born = _time
	section.node = _make_node(section)
	_build_mesh(section)
	sections.append(section)
	_committed = RibbonBuilder.Data.new(style.cross_segments)
	_origin_pending = true
	_clear_settled()


# Close the section at the start row of the next segment, so that the next one begins on the same edge.
func _freeze_at(next_segment: int) -> void:
	var closing := RibbonBuilder.Data.new(style.cross_segments)
	closing.origin = _committed.origin
	_emit_row(next_segment, 0.0, closing)
	_committed.append(closing)
	# The mesh that showed the settled rows becomes the section (no new node).
	var section := _settled if _settled != null else _new_section()
	_settled = null
	_settled_rows = 0
	section.data = _committed
	section.born = _time
	_build_mesh(section)
	sections.append(section)
	_committed = RibbonBuilder.Data.new(style.cross_segments)
	_origin_pending = true


func _make_node(section: Section) -> MeshInstance3D:
	var node := MeshInstance3D.new()
	node.mesh = section.mesh
	node.material_override = section.material
	node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	if container != null:
		container.add_child(node)
	return node


func _build_mesh(section: Section) -> void:
	var data := section.data
	section.mesh.clear_surfaces()
	if data.rows < 2 or section.node == null:
		return
	section.mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, data.to_arrays())
	if section.node.is_inside_tree():
		section.node.global_position = data.origin
	else:
		section.node.position = data.origin


func _clear_head() -> void:
	if _head != null:
		_free_section(_head)
		_head = null
	_clear_settled()


func _clear_settled() -> void:
	if _settled != null:
		_free_section(_settled)
		_settled = null
	_settled_rows = 0


func _free_section(section: Section) -> void:
	if section.node != null and is_instance_valid(section.node):
		section.node.queue_free() if section.node.is_inside_tree() else section.node.free()
	section.node = null
