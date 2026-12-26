@tool
extends EditorPlugin
func find_all(n: Node, cls: String, out: Array):
	if n.is_class(cls): out.append(n)
	for c in n.get_children(): find_all(c, cls, out)
func tag_text() -> String:
	var headers := []; find_all(get_editor_interface().get_base_control(), "NodeHeader", headers)
	for h in headers:
		if h.is_visible_in_tree():
			var buttons := []; find_all(h, "MenuButton", buttons)
			return buttons[0].text
	return "<no header>"
func _enter_tree():
	await get_tree().create_timer(2.0).timeout
	var ei := get_editor_interface()
	ei.open_scene_from_path("res://main.tscn")
	await get_tree().create_timer(1.0).timeout
	var a := ei.get_edited_scene_root().get_node("A")
	ei.get_selection().clear(); ei.get_selection().add_node(a)
	await get_tree().create_timer(0.8).timeout
	var ok := true
	var t0 := tag_text()
	ok = ok and t0 == tr("Untagged") or t0 == "Untagged"
	var ur := get_undo_redo()
	ur.create_action("Add group", UndoRedo.MERGE_DISABLE, a)
	ur.add_do_method(a, "add_to_group", "enemy", true)
	ur.add_undo_method(a, "remove_from_group", "enemy")
	ur.commit_action()
	await get_tree().create_timer(0.8).timeout
	var t1 := tag_text()
	print("after do: ", t1, " in_group=", a.is_in_group("enemy"), " groups=", a.get_groups())
	ok = ok and t1 == "enemy"
	var h := ur.get_history_undo_redo(ur.get_object_history_id(a))
	h.undo()
	await get_tree().create_timer(0.8).timeout
	var t2 := tag_text()
	print("after undo: ", t2)
	ok = ok and t2 == t0
	h.redo()
	await get_tree().create_timer(0.8).timeout
	var t3 := tag_text()
	print("after redo: ", t3)
	ok = ok and t3 == "enemy"
	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
