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
	inst.position = Vector2(5,5)
	var extra := Node2D.new(); extra.name="Extra"; inst.add_child(extra); extra.owner = root
	inst.get_node("B").queue_free()
	await get_tree().process_frame
	ei.get_selection().clear(); ei.get_selection().add_node(inst)
	await get_tree().process_frame
	await get_tree().process_frame
	var menus := []; find_all(ei.get_base_control(), "PopupMenu", menus)
	for m in menus:
		for i in m.item_count:
			if "_open_overrides_dialog" in str(m.get_item_metadata(i)):
				m.get_item_metadata(i).call()
	await get_tree().process_frame
	var trees := []; find_all(ei.get_base_control(), "Tree", trees)
	var found = null
	for t in trees:
		var r = t.get_root()
		if r and r.get_child_count() > 0 and t.columns == 3:
			found = t
	var ok = found != null
	if found:
		for it in found.get_root().get_children(): print("ENTRY: ", it.get_text(0))
		# revert the added node
		for it in found.get_root().get_children():
			if it.get_text(0).ends_with("Extra"):
				found.button_clicked.emit(it, 1, 0, 1)
		await get_tree().process_frame
		await get_tree().process_frame
		print("Extra gone: ", inst.get_node_or_null("Extra") == null)
		ok = ok and inst.get_node_or_null("Extra") == null
		for it in found.get_root().get_children():
			if it.get_text(0).ends_with(": B"):
				found.button_clicked.emit(it, 1, 0, 1)
		await get_tree().process_frame
		await get_tree().process_frame
		print("B back: ", inst.get_node_or_null("B") != null, " owner ", inst.get_node_or_null("B").owner if inst.get_node_or_null("B") else null)
		ok = ok and inst.get_node_or_null("B") != null
		for it in found.get_root().get_children(): print("LEFT: ", it.get_text(0))
	for it in found.get_root().get_children():
		if it.get_text(0).begins_with(".: position"):
			found.button_clicked.emit(it, 2, 1, 1)
	await get_tree().process_frame
	var txt := FileAccess.get_file_as_string("res://prefab.tscn")
	ok = ok and "position" in txt
	ei.save_scene()
	await get_tree().process_frame
	var scene_txt := FileAccess.get_file_as_string("res://main.tscn")
	print("SCENE: ", scene_txt)
	ok = ok and not ("position = Vector2(5, 5)" in scene_txt)
	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
