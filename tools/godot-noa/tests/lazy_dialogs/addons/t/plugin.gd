@tool
extends EditorPlugin

# Big editor dialogs stay out of the scene tree until first used. This opens each one
# through the real menu entry and checks it appears, is visible, and works a second time.

func _find_menu_item(root: Node, text_part: String) -> Array:
	for n in root.find_children("*", "PopupMenu", true, false):
		var pm := n as PopupMenu
		for i in pm.item_count:
			if pm.get_item_text(i) != text_part:
				continue
			if pm.get_signal_connection_list("id_pressed").size() > 0:
				return [pm, i, "id_pressed", pm.get_item_id(i)]
			if pm.get_signal_connection_list("index_pressed").size() > 0:
				return [pm, i, "index_pressed", i]
	return []

func _dialog(cls: String) -> Window:
	var base := get_editor_interface().get_base_control()
	var found := base.find_children("*", cls, true, false)
	return found[0] if found.size() > 0 else null

func _check(cls: String, menu_text: String) -> bool:
	var base := get_editor_interface().get_base_control()
	var before := _dialog(cls) != null
	var entry := _find_menu_item(base, menu_text)
	if entry.is_empty():
		print(cls, ": menu entry not found: ", menu_text)
		return false
	var ok := not before
	for round in 2:
		entry[0].emit_signal(entry[2], entry[3])
		for i in 5:
			await get_tree().process_frame
		var d := _dialog(cls)
		var shown := d != null and d.visible
		print(cls, " round ", round, ": before=", before, " in tree=", d != null, " visible=", shown)
		ok = ok and shown
		if d:
			d.hide()
		for i in 3:
			await get_tree().process_frame
	return ok

func _enter_tree() -> void:
	await get_tree().create_timer(2.0).timeout
	var ok := true
	ok = (await _check("ProjectExportDialog", "Export...")) and ok
	ok = (await _check("OrphanResourcesDialog", "Orphan Resource Explorer...")) and ok
	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit(0 if ok else 1)
