@tool
extends EditorPlugin
## Adds Project > Tools > Level Kit (new blocks, baking) and, for a selected LevelBlock3D, the Level Kit
## panel, the selection of vertices, edges and faces in the 3D viewport, and the move handles.
##
## Viewport keys while a block is selected: 0 object mode, 1 vertices, 2 edges, 3 faces, Delete removes the
## selected faces. Click picks, Shift+click toggles, dragging a rectangle selects (Shift adds).

const MENU_TITLE := "Level Kit"
const ID_BAKE_SELECTED := 100
const ID_BAKE_ALL := 101

var session := LevelEditSession.new()

var _menu: PopupMenu
var _export_plugin: EditorExportPlugin
var _gizmo_plugin: LevelGizmoPlugin
var _panel: LevelPanel
var _press := {} ## the left mouse button is down in the viewport: {pos, shift, dragging, current}


func _enter_tree() -> void:
	_menu = PopupMenu.new()
	for i in LevelShapes.KINDS.size():
		_menu.add_item("New %s" % String(LevelShapes.KINDS[i]).capitalize(), i)
	_menu.add_separator()
	_menu.add_item("Bake Selected Blocks", ID_BAKE_SELECTED)
	_menu.add_item("Bake All Blocks in Scene", ID_BAKE_ALL)
	_menu.id_pressed.connect(_on_menu)
	add_tool_submenu_item(MENU_TITLE, _menu)
	_export_plugin = preload("res://addons/level_kit/level_export.gd").new()
	add_export_plugin(_export_plugin)
	session.record = _record_undo
	session.changed.connect(_on_session_changed)
	_gizmo_plugin = LevelGizmoPlugin.new()
	_gizmo_plugin.session = session
	add_node_3d_gizmo_plugin(_gizmo_plugin)
	_panel = LevelPanel.new()
	_panel.setup(session)
	_panel.bake_requested.connect(func() -> void: _bake([session.block] if session.block != null else []))
	_panel.unique_requested.connect(_make_unique)
	_panel.visible = false
	add_control_to_container(CONTAINER_SPATIAL_EDITOR_SIDE_RIGHT, _panel)


func _exit_tree() -> void:
	remove_tool_menu_item(MENU_TITLE)
	remove_export_plugin(_export_plugin)
	_export_plugin = null
	remove_node_3d_gizmo_plugin(_gizmo_plugin)
	_gizmo_plugin = null
	remove_control_from_container(CONTAINER_SPATIAL_EDITOR_SIDE_RIGHT, _panel)
	_panel.queue_free()
	_panel = null


# ---- editing the selected block ----

func _handles(object: Object) -> bool:
	return object is LevelBlock3D


func _edit(object: Object) -> void:
	var block := object as LevelBlock3D
	if block == session.block:
		return
	_detach()
	session.block = block
	session.selection.clear()
	session.object_mode = true
	if block != null and block.level_mesh != null:
		block.level_mesh.changed.connect(_on_mesh_changed)
	_on_session_changed()


func _make_visible(visible: bool) -> void:
	if _panel != null:
		_panel.visible = visible
	if not visible:
		_detach()
		session.block = null
		session.selection.clear()
		session.object_mode = true
		if _panel != null:
			_panel.refresh()


func _detach() -> void:
	var old := session.block
	if old != null and is_instance_valid(old):
		if old.level_mesh != null and old.level_mesh.changed.is_connected(_on_mesh_changed):
			old.level_mesh.changed.disconnect(_on_mesh_changed)
		session.object_mode = true
		old.update_gizmos()


func _on_mesh_changed() -> void:
	# an undo step or an edit in the inspector can change the mesh under the selection
	if session.block != null and session.block.level_mesh != null:
		session.selection.sanitize(session.block.level_mesh)
	_on_session_changed()


func _on_session_changed() -> void:
	if session.block != null and is_instance_valid(session.block):
		session.block.update_gizmos()
	if _panel != null:
		_panel.refresh()
	update_overlays()


func _record_undo(label: String, before: Dictionary, after: Dictionary) -> void:
	var block := session.block
	var undo := get_undo_redo()
	undo.create_action(label, UndoRedo.MERGE_DISABLE, block)
	undo.add_do_method(block, "apply_level_snapshot", after)
	undo.add_undo_method(block, "apply_level_snapshot", before)
	undo.commit_action()


func _make_unique() -> void:
	var block := session.block
	if block == null or block.level_mesh == null:
		return
	var undo := get_undo_redo()
	undo.create_action("Make Level Mesh Unique", UndoRedo.MERGE_DISABLE, block)
	undo.add_do_property(block, "level_mesh", block.level_mesh.clone())
	undo.add_undo_property(block, "level_mesh", block.level_mesh)
	undo.commit_action()
	_detach()
	if block.level_mesh != null:
		block.level_mesh.changed.connect(_on_mesh_changed)
	_on_session_changed()


func _forward_3d_gui_input(camera: Camera3D, event: InputEvent) -> int:
	if not session.sub_object_mode():
		if event is InputEventKey and event.pressed and not event.echo and session.block != null and not event.ctrl_pressed and not event.alt_pressed:
			if _key_mode(event.keycode):
				return AFTER_GUI_INPUT_STOP
		return AFTER_GUI_INPUT_PASS
	if event is InputEventKey and event.pressed and not event.echo:
		if event.keycode == KEY_DELETE and not (event.ctrl_pressed or event.alt_pressed):
			return AFTER_GUI_INPUT_STOP if session.delete_selected() else AFTER_GUI_INPUT_PASS
		if not (event.ctrl_pressed or event.alt_pressed or event.shift_pressed) and _key_mode(event.keycode):
			return AFTER_GUI_INPUT_STOP
		return AFTER_GUI_INPUT_PASS
	if event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
		if event.pressed:
			if event.alt_pressed or _over_handle(camera, event.position):
				return AFTER_GUI_INPUT_PASS
			_press = {"pos": event.position, "shift": event.shift_pressed, "dragging": false, "current": event.position}
			return AFTER_GUI_INPUT_STOP
		if not _press.is_empty():
			var press := _press
			_press = {}
			if press["dragging"]:
				var rect := Rect2(press["pos"], Vector2.ZERO).expand(event.position).abs()
				session.box_select(camera, rect, press["shift"])
			else:
				session.click(camera, event.position, false, press["shift"])
			update_overlays()
			return AFTER_GUI_INPUT_STOP
	if event is InputEventMouseMotion and not _press.is_empty():
		_press["current"] = event.position
		if not _press["dragging"] and event.position.distance_to(_press["pos"]) > 6.0:
			_press["dragging"] = true
		update_overlays()
		return AFTER_GUI_INPUT_STOP
	return AFTER_GUI_INPUT_PASS


## Keys 0 to 3 switch the mode. Returns true when the key was one of them.
func _key_mode(keycode: int) -> bool:
	var mode := -2
	match keycode:
		KEY_0:
			mode = -1
		KEY_1:
			mode = LevelSelection.Mode.VERTEX
		KEY_2:
			mode = LevelSelection.Mode.EDGE
		KEY_3:
			mode = LevelSelection.Mode.FACE
	if mode == -2:
		return false
	session.set_mode(mode)
	return true


## True when a click at pos would grab one of the move handles (those clicks belong to the editor).
func _over_handle(camera: Camera3D, pos: Vector2) -> bool:
	var m := session.mesh()
	if m == null or session.selection.is_empty():
		return false
	var pivot := session.selection.pivot(m)
	var reach := maxf(0.6, maxf(0.5, m.get_aabb().get_longest_axis_size()) * 0.35)
	var xform := session.block.global_transform
	for axis: Vector3 in LevelGizmoPlugin.AXES:
		var world := xform * (pivot + axis * reach)
		if not camera.is_position_behind(world) and camera.unproject_position(world).distance_to(pos) < 18.0:
			return true
	return false


func _forward_3d_draw_over_viewport(overlay: Control) -> void:
	if not session.sub_object_mode():
		return
	if not _press.is_empty() and _press["dragging"]:
		var rect := Rect2(_press["pos"], Vector2.ZERO).expand(_press["current"]).abs()
		overlay.draw_rect(rect, Color(1.0, 0.78, 0.25, 0.18))
		overlay.draw_rect(rect, Color(1.0, 0.78, 0.25, 0.9), false, 1.0)
	var names := ["Vertex", "Edge", "Face"]
	var text := "Level Kit: %s mode, %d selected" % [names[session.selection.mode], session.selection.count()]
	overlay.draw_string(ThemeDB.fallback_font, Vector2(12, overlay.size.y - 12), text, HORIZONTAL_ALIGNMENT_LEFT, -1, 14, Color(1.0, 0.78, 0.25))


func _on_menu(id: int) -> void:
	match id:
		ID_BAKE_SELECTED:
			var blocks: Array[LevelBlock3D] = []
			for node in get_editor_interface().get_selection().get_selected_nodes():
				blocks.append_array(LevelBake.find_blocks(node))
			_bake(blocks)
		ID_BAKE_ALL:
			var root := get_editor_interface().get_edited_scene_root()
			_bake(LevelBake.find_blocks(root) if root != null else [])
		_:
			if id >= 0 and id < LevelShapes.KINDS.size():
				_add_block(LevelShapes.KINDS[id])


func _add_block(kind: String) -> void:
	var root := get_editor_interface().get_edited_scene_root()
	if root == null:
		push_warning("Level Kit: open a 3D scene first.")
		return
	var parent: Node = root
	var selected := get_editor_interface().get_selection().get_selected_nodes()
	if selected.size() == 1 and selected[0] is Node3D:
		parent = selected[0]
	if not (parent is Node3D):
		push_warning("Level Kit: the scene root is not a Node3D.")
		return
	var block := LevelBlock3D.new()
	block.name = kind.capitalize().replace(" ", "")
	block.level_mesh = LevelShapes.create(kind)
	var undo := get_undo_redo()
	undo.create_action("Add Level Block")
	undo.add_do_method(parent, "add_child", block, true)
	undo.add_do_method(block, "set_owner", root)
	undo.add_do_reference(block)
	undo.add_undo_method(parent, "remove_child", block)
	undo.commit_action()
	get_editor_interface().get_selection().clear()
	get_editor_interface().get_selection().add_node(block)


func _bake(blocks: Array[LevelBlock3D]) -> void:
	if blocks.is_empty():
		push_warning("Level Kit: no Level Blocks to bake.")
		return
	var undo := get_undo_redo()
	undo.create_action("Bake Level Blocks")
	for block in blocks:
		var baked := LevelBake.bake(block)
		undo.add_do_method(block, "replace_with_baked", baked)
		undo.add_do_reference(baked)
		undo.add_undo_method(block, "restore_from_baked", baked)
		undo.add_undo_reference(block)
	undo.commit_action()
	print("Level Kit: baked %d block(s)." % blocks.size())
