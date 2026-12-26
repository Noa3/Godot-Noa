@tool
extends EditorPlugin
## Spline Kit. The nodes register themselves through their class names (RibbonLine3D, RibbonTrail3D, SplineMesh3D,
## SplineScatter3D, SplinePath3D, SplineJunction3D), so they show in the Create Node dialog once the package is
## installed. The plugin adds the editing tools: width handles on a [SplinePath3D] and a Spline menu in the 3D
## editor's toolbar.

const _GizmoPlugin := preload("res://addons/spline_kit/spline_gizmo_plugin.gd")

enum Action {
	SMOOTH_ALL,
	LINEAR_ALL,
	MIRRORED_ALL,
	ALIGNED_ALL,
	FREE_ALL,
	SUBDIVIDE,
	REVERSE,
	SNAP_GROUND,
	SNAP_GRID,
	RESET_WIDTHS,
	SNAP_JUNCTION,
}

var _gizmo_plugin: EditorNode3DGizmoPlugin
var _menu: MenuButton
var _target: Node


func _enter_tree() -> void:
	_gizmo_plugin = _GizmoPlugin.new()
	add_node_3d_gizmo_plugin(_gizmo_plugin)
	_menu = MenuButton.new()
	_menu.text = tr("Spline")
	_menu.visible = false
	var popup := _menu.get_popup()
	popup.add_item(tr("Smooth All Points"), Action.SMOOTH_ALL)
	popup.add_item(tr("Corners (Linear) at All Points"), Action.LINEAR_ALL)
	popup.add_item(tr("Mirrored Handles at All Points"), Action.MIRRORED_ALL)
	popup.add_item(tr("Aligned Handles at All Points"), Action.ALIGNED_ALL)
	popup.add_item(tr("Free Handles at All Points"), Action.FREE_ALL)
	popup.add_separator()
	popup.add_item(tr("Subdivide (Add Point in Every Segment)"), Action.SUBDIVIDE)
	popup.add_item(tr("Reverse Direction"), Action.REVERSE)
	popup.add_item(tr("Snap All Points to Ground"), Action.SNAP_GROUND)
	popup.add_item(tr("Snap All Points to Grid"), Action.SNAP_GRID)
	popup.add_item(tr("Reset Widths"), Action.RESET_WIDTHS)
	popup.add_separator()
	popup.add_item(tr("Snap Roads to Junction"), Action.SNAP_JUNCTION)
	popup.id_pressed.connect(_on_action)
	add_control_to_container(CONTAINER_SPATIAL_EDITOR_MENU, _menu)
	EditorInterface.get_selection().selection_changed.connect(_on_selection_changed)
	_on_selection_changed()


func _exit_tree() -> void:
	if EditorInterface.get_selection().selection_changed.is_connected(_on_selection_changed):
		EditorInterface.get_selection().selection_changed.disconnect(_on_selection_changed)
	remove_node_3d_gizmo_plugin(_gizmo_plugin)
	if _menu != null:
		remove_control_from_container(CONTAINER_SPATIAL_EDITOR_MENU, _menu)
		_menu.queue_free()
		_menu = null


func _on_selection_changed() -> void:
	_target = null
	var selected := EditorInterface.get_selection().get_selected_nodes()
	if selected.size() == 1 and (selected[0] is SplinePath3D or selected[0] is SplineJunction3D):
		_target = selected[0]
	if _menu == null:
		return
	_menu.visible = _target != null
	var popup := _menu.get_popup()
	var is_path := _target is SplinePath3D
	for id in Action.values():
		var index := popup.get_item_index(id)
		if index >= 0:
			popup.set_item_disabled(index, is_path == (id == Action.SNAP_JUNCTION))


func _on_action(id: int) -> void:
	run_action(id)


## Runs one menu entry on the selected node, as one undo step.
func run_action(id: int) -> void:
	if _target == null:
		return
	if _target is SplineJunction3D:
		if id == Action.SNAP_JUNCTION:
			_run_on_junction(_target as SplineJunction3D)
		return
	var path := _target as SplinePath3D
	var before := path.snapshot()
	match id:
		Action.SMOOTH_ALL:
			path.set_all_modes(SplinePath3D.TangentMode.SMOOTH)
		Action.LINEAR_ALL:
			path.set_all_modes(SplinePath3D.TangentMode.LINEAR)
		Action.MIRRORED_ALL:
			path.set_all_modes(SplinePath3D.TangentMode.MIRRORED)
		Action.ALIGNED_ALL:
			path.set_all_modes(SplinePath3D.TangentMode.ALIGNED)
		Action.FREE_ALL:
			path.set_all_modes(SplinePath3D.TangentMode.FREE)
		Action.SUBDIVIDE:
			path.subdivide()
		Action.REVERSE:
			path.reverse()
		Action.SNAP_GROUND:
			path.snap_all_to_ground()
		Action.SNAP_GRID:
			path.snap_all_to_grid()
		Action.RESET_WIDTHS:
			var widths := PackedFloat32Array()
			widths.resize(path.get_point_count())
			widths.fill(1.0)
			path.point_widths = widths
		_:
			return
	var after := path.snapshot()
	var undo_redo := get_undo_redo()
	undo_redo.create_action(tr("Spline edit"))
	undo_redo.add_do_method(path, "restore", after)
	undo_redo.add_undo_method(path, "restore", before)
	undo_redo.commit_action(false)


func _run_on_junction(junction: SplineJunction3D) -> void:
	var undo_redo := get_undo_redo()
	var before: Array = []
	var paths: Array[SplinePath3D] = []
	for np in junction.connections:
		var node := junction.get_node_or_null(np)
		if node is SplinePath3D:
			paths.append(node)
			before.append((node as SplinePath3D).snapshot())
	junction.snap_paths()
	undo_redo.create_action(tr("Snap roads to junction"))
	for i in paths.size():
		undo_redo.add_do_method(paths[i], "restore", paths[i].snapshot())
		undo_redo.add_undo_method(paths[i], "restore", before[i])
	undo_redo.commit_action(false)
