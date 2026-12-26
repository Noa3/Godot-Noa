@tool
extends EditorPlugin
func find_all(n: Node, cls: String, out: Array):
	if n.is_class(cls): out.append(n)
	for c in n.get_children(): find_all(c, cls, out)
func _enter_tree():
	await get_tree().create_timer(2.0).timeout
	var ei := get_editor_interface()
	ei.open_scene_from_path("res://main.tscn")
	await get_tree().create_timer(1.0).timeout
	var root := ei.get_edited_scene_root()
	var inst := root.get_node("P")
	root.set_editable_instance(inst, true)
	ei.get_selection().clear(); ei.get_selection().add_node(inst.get_node("B"))
	await get_tree().process_frame
	await get_tree().process_frame
	var ev := InputEventKey.new()
	ev.keycode = KEY_DELETE; ev.shift_pressed = true; ev.pressed = true
	Input.parse_input_event(ev)
	await get_tree().process_frame
	await get_tree().process_frame
	var ok := inst.get_node_or_null("B") == null
	print("B removed: ", ok, " meta: ", inst.get_meta("_removed_nodes", []))
	var ms := []; find_all(ei.get_base_control(), 'PopupMenu', ms)
	for m in ms:
		for i in m.item_count:
			if m.get_item_text(i).begins_with('Undo'): m.id_pressed.emit(m.get_item_id(i)); m.index_pressed.emit(i); print('undo item ', m.get_item_text(i))
	await get_tree().process_frame
	await get_tree().process_frame
	await get_tree().process_frame
	var und := inst.get_node_or_null('B')
	print('undo restored: ', und != null, ' owner ok: ', und != null and und.owner == inst, ' meta: ', inst.get_meta('_removed_nodes', []))
	ok = ok and und != null and und.owner == inst and not inst.has_meta('_removed_nodes')
	await get_tree().process_frame
	for m in ms:
		for i in m.item_count:
			if m.get_item_text(i).begins_with('Redo'): m.id_pressed.emit(m.get_item_id(i)); m.index_pressed.emit(i); print('redo item')
	await get_tree().process_frame
	await get_tree().process_frame
	ok = ok and inst.get_node_or_null('B') == null and inst.has_meta('_removed_nodes')
	ei.save_scene()
	await get_tree().process_frame
	print("FILE: ", FileAccess.get_file_as_string("res://main.tscn"))
	# reload from disk
	var packed: PackedScene = ResourceLoader.load("res://main.tscn", "", ResourceLoader.CACHE_MODE_IGNORE)
	var n := packed.instantiate()
	var reloaded_ok = n.get_node("P").get_node_or_null("B") == null and n.get_node("P").get_node_or_null("A") != null
	print("reload: B gone, A kept: ", reloaded_ok)
	ok = ok and reloaded_ok
	# undo
	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
