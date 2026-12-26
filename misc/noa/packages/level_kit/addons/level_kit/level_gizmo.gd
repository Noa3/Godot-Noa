@tool
class_name LevelGizmoPlugin
extends EditorNode3DGizmoPlugin
## Draws the edges, vertices and selected faces of the block that is being edited, and the three handles
## that move the selection along the block's axes.

const AXES := [Vector3.RIGHT, Vector3.UP, Vector3.BACK]
const AXIS_NAMES := ["X", "Y", "Z"]

## Set by the plugin: the state of the current edit session.
var session: LevelEditSession


func _init() -> void:
	create_material("edge", Color(0.78, 0.8, 0.85, 0.55), false, true)
	create_material("edge_selected", Color(1.0, 0.78, 0.25, 1.0), false, true)
	create_material("point", Color(0.9, 0.92, 1.0, 0.9), false, true)
	create_material("point_selected", Color(1.0, 0.78, 0.25, 1.0), false, true)
	create_material("fill", Color(1.0, 0.72, 0.2, 0.3), false, true)
	create_material("axis_x", Color(0.95, 0.25, 0.25), false, true)
	create_material("axis_y", Color(0.4, 0.85, 0.3), false, true)
	create_material("axis_z", Color(0.3, 0.5, 0.95), false, true)
	create_handle_material("handle")


func _get_gizmo_name() -> String:
	return "LevelBlock"


func _has_gizmo(node: Node3D) -> bool:
	return node is LevelBlock3D


func _redraw(gizmo: EditorNode3DGizmo) -> void:
	gizmo.clear()
	var block := gizmo.get_node_3d() as LevelBlock3D
	if session == null or block == null or block != session.block or block.level_mesh == null or not session.sub_object_mode():
		return
	var m := block.level_mesh
	var sel := session.selection
	var size := maxf(0.5, m.get_aabb().get_longest_axis_size())
	var tick := clampf(size * 0.012, 0.02, 0.12)
	var plain := PackedVector3Array()
	var chosen := PackedVector3Array()
	for e: Vector2i in m.unique_edges():
		var target := chosen if sel.edges.has(LevelMesh.edge_key(e.x, e.y)) else plain
		target.append(m.positions[e.x])
		target.append(m.positions[e.y])
	if not plain.is_empty():
		gizmo.add_lines(plain, get_material("edge", gizmo))
	if not chosen.is_empty():
		gizmo.add_lines(chosen, get_material("edge_selected", gizmo))
	if sel.mode != LevelSelection.Mode.FACE:
		var dots := PackedVector3Array()
		var picked := PackedVector3Array()
		for v in m.positions.size():
			var target := picked if sel.vertices.has(v) else dots
			var p := m.positions[v]
			for axis: Vector3 in AXES:
				target.append(p - axis * tick)
				target.append(p + axis * tick)
		if not dots.is_empty():
			gizmo.add_lines(dots, get_material("point", gizmo))
		if not picked.is_empty():
			gizmo.add_lines(picked, get_material("point_selected", gizmo))
	if not sel.faces.is_empty() and sel.mode == LevelSelection.Mode.FACE:
		var points := PackedVector3Array()
		for f: int in sel.faces:
			var loop: PackedInt32Array = m.faces[f]
			for corner in LevelBuild.triangulate_face(m, f):
				points.append(m.positions[loop[corner]])
		var arrays: Array = []
		arrays.resize(Mesh.ARRAY_MAX)
		arrays[Mesh.ARRAY_VERTEX] = points
		var fill := ArrayMesh.new()
		fill.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
		gizmo.add_mesh(fill, get_material("fill", gizmo))
	if not sel.is_empty():
		var pivot := sel.pivot(m)
		var reach := maxf(0.6, size * 0.35)
		var ends := PackedVector3Array()
		var ids := PackedInt32Array()
		for i in 3:
			var tip: Vector3 = pivot + AXES[i] * reach
			gizmo.add_lines(PackedVector3Array([pivot, tip]), get_material("axis_" + String(AXIS_NAMES[i]).to_lower(), gizmo))
			ends.append(tip)
			ids.append(i)
		gizmo.add_handles(ends, get_material("handle", gizmo), ids)


func _get_handle_name(_gizmo: EditorNode3DGizmo, handle_id: int, _secondary: bool) -> String:
	return "Move " + String(AXIS_NAMES[handle_id])


func _get_handle_value(gizmo: EditorNode3DGizmo, _handle_id: int, _secondary: bool) -> Variant:
	var block := gizmo.get_node_3d() as LevelBlock3D
	session.begin_drag(block.level_mesh)
	return null


func _set_handle(gizmo: EditorNode3DGizmo, handle_id: int, _secondary: bool, camera: Camera3D, screen_pos: Vector2) -> void:
	var block := gizmo.get_node_3d() as LevelBlock3D
	var inverse := block.global_transform.affine_inverse()
	var origin := inverse * camera.project_ray_origin(screen_pos)
	var direction := (inverse.basis * camera.project_ray_normal(screen_pos)).normalized()
	session.drag_to(block.level_mesh, AXES[handle_id], origin, direction)
	block.update_gizmos()


func _commit_handle(gizmo: EditorNode3DGizmo, _handle_id: int, _secondary: bool, _restore: Variant, cancel: bool) -> void:
	var block := gizmo.get_node_3d() as LevelBlock3D
	session.end_drag(block, cancel)
	block.update_gizmos()
