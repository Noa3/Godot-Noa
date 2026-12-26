@tool
extends EditorNode3DGizmoPlugin
## Draws the width of a [SplinePath3D] at each point and lets you drag it: one handle on each side of every point,
## dragging either changes the point's width. Hold Ctrl to snap to steps of 0.1.

const _FALLBACK_HALF_WIDTH := 3.0
const _MIN_WIDTH := 0.05


func _init() -> void:
	create_material("width_line", Color(1.0, 0.8, 0.25, 0.9))
	create_handle_material("width_handle")


func _get_gizmo_name() -> String:
	return "SplineWidth"


func _has_gizmo(node: Node3D) -> bool:
	return node is SplinePath3D


func _get_priority() -> int:
	return 1


func _base_half_width(path: SplinePath3D) -> float:
	for child in path.get_children():
		if child is SplineMesh3D:
			var half: float = (child as SplineMesh3D).get_half_width()
			if half > 0.0:
				return half
	return _FALLBACK_HALF_WIDTH


# The point's side direction (local) and the point itself.
func _frame_at(path: SplinePath3D, index: int) -> Transform3D:
	var curve := path.curve
	var offset := curve.get_closest_offset(curve.get_point_position(index))
	var length := curve.get_baked_length()
	var frame := curve.sample_baked_with_rotation(clampf(offset, 0.0, maxf(length - 0.0005, 0.0)), true, true)
	frame.origin = curve.get_point_position(index)
	return frame


func _redraw(gizmo: EditorNode3DGizmo) -> void:
	gizmo.clear()
	var path := gizmo.get_node_3d() as SplinePath3D
	if path == null or path.curve == null or path.curve.point_count == 0 or path.curve.get_baked_length() <= 0.0:
		return
	var half := _base_half_width(path)
	var lines := PackedVector3Array()
	var handles := PackedVector3Array()
	var ids := PackedInt32Array()
	for i in path.curve.point_count:
		var frame := _frame_at(path, i)
		var reach := half * path.get_point_width(i)
		var left := frame.origin - frame.basis.x * reach
		var right := frame.origin + frame.basis.x * reach
		lines.push_back(left)
		lines.push_back(right)
		handles.push_back(left)
		handles.push_back(right)
		ids.push_back(i * 2)
		ids.push_back(i * 2 + 1)
	gizmo.add_lines(lines, get_material("width_line", gizmo))
	gizmo.add_handles(handles, get_material("width_handle", gizmo), ids)


func _get_handle_name(gizmo: EditorNode3DGizmo, handle_id: int, secondary: bool) -> String:
	return "Width of point %d" % (handle_id / 2)


func _get_handle_value(gizmo: EditorNode3DGizmo, handle_id: int, secondary: bool) -> Variant:
	var path := gizmo.get_node_3d() as SplinePath3D
	return path.get_point_width(handle_id / 2)


func _set_handle(gizmo: EditorNode3DGizmo, handle_id: int, secondary: bool, camera: Camera3D, screen_pos: Vector2) -> void:
	var path := gizmo.get_node_3d() as SplinePath3D
	var index := handle_id / 2
	var frame := _frame_at(path, index)
	var to_global := path.global_transform
	var origin := to_global * frame.origin
	var side := (to_global.basis * frame.basis.x).normalized()
	var ray_from := camera.project_ray_origin(screen_pos)
	var ray_to := ray_from + camera.project_ray_normal(screen_pos) * 4000.0
	var closest := Geometry3D.get_closest_points_between_segments(origin - side * 500.0, origin + side * 500.0, ray_from, ray_to)
	var lateral := absf((closest[0] - origin).dot(side))
	# Scale of the node (non-uniform scale is not supported here).
	var node_scale := to_global.basis.x.length()
	var width := lateral / maxf(_base_half_width(path) * node_scale, 0.001)
	if Input.is_key_pressed(KEY_CTRL):
		width = snappedf(width, 0.1)
	path.set_point_width(index, maxf(width, _MIN_WIDTH))


func _commit_handle(gizmo: EditorNode3DGizmo, handle_id: int, secondary: bool, restore: Variant, cancel: bool) -> void:
	var path := gizmo.get_node_3d() as SplinePath3D
	var index := handle_id / 2
	if cancel:
		path.set_point_width(index, restore)
		return
	var undo_redo := EditorInterface.get_editor_undo_redo()
	undo_redo.create_action("Change point width")
	undo_redo.add_do_method(path, "set_point_width", index, path.get_point_width(index))
	undo_redo.add_undo_method(path, "set_point_width", index, restore)
	undo_redo.commit_action(false)
