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
	inst.position = Vector2(7, 7)
	ei.get_selection().clear(); ei.get_selection().add_node(inst)
	await get_tree().process_frame
	await get_tree().process_frame
	var menus := []; find_all(ei.get_base_control(), "PopupMenu", menus)
	for m in menus:
		for i in m.item_count:
			if m.get_item_text(i) == "Prefab: Overrides...": m.get_item_metadata(i).call()
	await get_tree().process_frame
	var trees := []; find_all(ei.get_base_control(), "Tree", trees)
	var found = null
	for t in trees:
		if t.columns == 3 and t.get_root() and t.get_root().get_child_count() > 0: found = t
	var ok = found != null
	if found:
		for it in found.get_root().get_children():
			print("ENTRY: ", it.get_text(0))
			if it.get_text(0).begins_with(".: position"):
				found.button_clicked.emit(it, 2, 1, 1)
	await get_tree().process_frame
	await get_tree().process_frame
	print("B absent after apply: ", inst.get_node_or_null("B") == null, " meta: ", inst.get_meta("_removed_nodes", []))
	ok = ok and inst.get_node_or_null("B") == null and inst.has_meta("_removed_nodes")
	ei.save_scene()
	await get_tree().process_frame
	var txt := FileAccess.get_file_as_string("res://main.tscn")
	ok = ok and not ("position = Vector2(7, 7)" in txt) and ("_removed_nodes" in txt)
	var n: Node = (ResourceLoader.load("res://main.tscn", "", ResourceLoader.CACHE_MODE_IGNORE) as PackedScene).instantiate()
	ok = ok and n.get_node("P").get_node_or_null("B") == null and n.get_node("P").get_node_or_null("A") != null and n.get_node("P").position == Vector2(7, 7)
	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
