@tool
extends EditorPlugin


func _enter_tree() -> void:
	_run.call_deferred()


func _run() -> void:
	await get_tree().create_timer(1.0).timeout
	EditorInterface.open_scene_from_path("res://scene.tscn")
	await get_tree().create_timer(1.0).timeout
	var root := EditorInterface.get_edited_scene_root()
	EditorInterface.edit_node(root)
	await get_tree().create_timer(1.0).timeout

	var menus: Array[MenuButton] = []
	_find_menus(EditorInterface.get_inspector(), menus)
	var ok := not menus.is_empty()
	if ok:
		# Id 3 is "Remove Component".
		menus[0].get_popup().id_pressed.emit(3)
		await get_tree().create_timer(0.5).timeout
		ok = ok and root.get_child_count() == 0
		var urm := EditorInterface.get_editor_undo_redo()
		urm.get_history_undo_redo(urm.get_object_history_id(root)).undo()
		await get_tree().create_timer(0.5).timeout
		for path in ["Comp", "Comp/Child", "Comp/Child/Grand"]:
			var node := root.get_node_or_null(path)
			ok = ok and node != null and node.owner == root
	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit(0 if ok else 1)


func _find_menus(node: Node, out: Array[MenuButton]) -> void:
	if node is MenuButton and (node as MenuButton).text == "\u22ee":
		out.append(node)
	for child in node.get_children(true):
		_find_menus(child, out)
