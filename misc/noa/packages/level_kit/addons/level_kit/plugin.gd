@tool
extends EditorPlugin
## Adds Project > Tools > Level Kit: new blocks and baking. (Editing faces, edges and vertices comes from
## the Level Kit panel of the 3D editor, see level_edit_panel.gd.)

const MENU_TITLE := "Level Kit"
const ID_BAKE_SELECTED := 100
const ID_BAKE_ALL := 101

var _menu: PopupMenu
var _export_plugin: EditorExportPlugin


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


func _exit_tree() -> void:
	remove_tool_menu_item(MENU_TITLE)
	remove_export_plugin(_export_plugin)
	_export_plugin = null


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
		undo.add_do_method(LevelBake, "swap_in_tree", block, baked)
		undo.add_do_reference(baked)
		undo.add_undo_method(LevelBake, "swap_in_tree", baked, block)
		undo.add_undo_reference(block)
	undo.commit_action()
	print("Level Kit: baked %d block(s)." % blocks.size())
