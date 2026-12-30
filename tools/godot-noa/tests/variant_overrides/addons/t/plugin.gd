@tool
extends EditorPlugin
func find_all(n: Node, cls: String, out: Array):
	if n.is_class(cls): out.append(n)
	for c in n.get_children(): find_all(c, cls, out)
func _open_dialog(ei) -> Tree:
	var menus := []; find_all(ei.get_base_control(), "PopupMenu", menus)
	for m in menus:
		for i in m.item_count:
			if "_open_overrides_dialog" in str(m.get_item_metadata(i)):
				m.get_item_metadata(i).call()
	await get_tree().process_frame
	var trees := []; find_all(ei.get_base_control(), "Tree", trees)
	for t in trees:
		var r = t.get_root()
		if r and r.get_child_count() > 0 and t.columns == 3:
			return t
	return null
func _entries(t: Tree) -> Array:
	var out := []
	if t == null: return out
	for it in t.get_root().get_children(): out.append(it.get_text(0))
	return out
func _enter_tree():
	await get_tree().create_timer(2.0).timeout
	DirAccess.copy_absolute("res://base.tscn.orig", "res://base.tscn")
	DirAccess.copy_absolute("res://variant.tscn.orig", "res://variant.tscn")
	var ei := get_editor_interface()
	ei.get_resource_filesystem().scan()
	await get_tree().create_timer(2.0).timeout
	ei.open_scene_from_path("res://variant.tscn")
	await get_tree().create_timer(1.0).timeout
	var root := ei.get_edited_scene_root()
	var ok := root != null and root.name == "Variant"
	ei.get_selection().clear()
	await get_tree().process_frame
	var t := await _open_dialog(ei)
	var e := _entries(t)
	print("ENTRIES: ", e)
	ok = ok and t != null and e.size() == 3
	ok = ok and ".: position" in str(e) and "A: position" in str(e) and "Added node: C" in str(e)
	# Nothing about B (unchanged) or names.
	ok = ok and not ("B" in str(e).replace("Base", ""))

	# Revert A's position to the base value.
	for it in t.get_root().get_children():
		if it.get_text(0).begins_with("A: position"):
			t.button_clicked.emit(it, 1, 0, 1)
	await get_tree().process_frame
	await get_tree().process_frame
	print("A position after revert: ", root.get_node("A").position)
	ok = ok and root.get_node("A").position == Vector2(2, 2)

	# Apply the root position to the base.
	for it in t.get_root().get_children():
		if it.get_text(0).begins_with(".: position"):
			t.button_clicked.emit(it, 2, 1, 1)
	await get_tree().process_frame
	await get_tree().process_frame
	var base_txt := FileAccess.get_file_as_string("res://base.tscn")
	print("BASE: ", base_txt)
	ok = ok and "position = Vector2(5, 5)" in base_txt
	# The variant no longer has the root position as its own override.
	e = _entries(t)
	await get_tree().process_frame
	ei.save_scene()
	await get_tree().process_frame
	var var_txt := FileAccess.get_file_as_string("res://variant.tscn")
	print("VARIANT: ", var_txt)
	ok = ok and not ("position = Vector2(5, 5)" in var_txt) and "instance=" in var_txt

	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
