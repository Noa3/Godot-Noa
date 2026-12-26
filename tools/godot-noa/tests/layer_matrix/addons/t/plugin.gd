@tool
extends EditorPlugin
func find_all(n: Node, cls: String, out: Array):
	if n.is_class(cls): out.append(n)
	for c in n.get_children(): find_all(c, cls, out)
func _dialog(ei) -> Node:
	var ds := []; find_all(ei.get_base_control(), "ConfirmationDialog", ds)
	for d in ds:
		if d.title == "Layer Collision Matrix": return d
	return null
func _grid(ei) -> GridContainer:
	var gs := []; find_all(ei.get_base_control(), "GridContainer", gs)
	for g in gs:
		if g.get_parent() is ScrollContainer and g.get_parent().get_parent() is VBoxContainer and g.get_parent().get_parent().get_parent() is ConfirmationDialog:
			return g
	return null
func _checks(g: GridContainer) -> Array:
	var out := []
	for c in g.get_children():
		if c is CheckBox: out.append(c)
	return out
func _enter_tree():
	await get_tree().create_timer(2.0).timeout
	var ei := get_editor_interface()
	var menus := []; find_all(ei.get_base_control(), "PopupMenu", menus)
	for m in menus:
		for i in m.item_count:
			if "_open" in str(m.get_item_metadata(i)) and "LayerMatrix" in str(m.get_item_metadata(i)):
				m.get_item_metadata(i).call()
	await get_tree().process_frame
	# Switch to Physics 3D.
	var obs := []; find_all(ei.get_base_control(), "OptionButton", obs)
	for o in obs:
		if o.item_count == 2 and o.get_item_text(1) == "Physics 3D":
			o.select(1); o.item_selected.emit(1)
	await get_tree().process_frame
	var g := _grid(ei)
	var ok := g != null
	print("columns: ", g.columns if g else -1)
	ok = ok and g.columns == 4  # 3 named layers + label column
	var cbs := _checks(g)
	print("checkboxes: ", cbs.size())
	ok = ok and cbs.size() == 6  # half matrix incl. diagonal: 3+2+1
	var dlg := _dialog(ei)
	var btns := []
	var all_btns := []; find_all(dlg, "Button", all_btns)
	for b in all_btns:
		if b.get_class() == "Button": btns.append(b)
	for b in btns:
		if b.text == "Clear All": b.pressed.emit()
	await get_tree().process_frame
	await get_tree().process_frame
	cbs = _checks(_grid(ei))
	var all_off := true
	for c in cbs: all_off = all_off and not c.button_pressed
	ok = ok and all_off
	# Layer 1 x layer 2 (second checkbox of the first row).
	cbs[1].button_pressed = true
	await get_tree().process_frame
	await get_tree().process_frame
	g = _grid(ei); cbs = _checks(g)
	var states := []
	for c in cbs: states.append(c.button_pressed)
	print("after toggle: ", states)
	ok = ok and states == [false, true, false, false, false, false]
	# Check all / clear all.
	for b in btns:
		if b.text == "Check All": b.pressed.emit()
	await get_tree().process_frame
	await get_tree().process_frame
	cbs = _checks(_grid(ei))
	var all_on := true
	for c in cbs: all_on = all_on and c.button_pressed
	ok = ok and all_on
	for b in btns:
		if b.text == "Clear All": b.pressed.emit()
	await get_tree().process_frame
	await get_tree().process_frame
	cbs = _checks(_grid(ei))
	all_off = true
	for c in cbs: all_off = all_off and not c.button_pressed
	ok = ok and all_off
	# All layers when "only named" is off.
	var cks := []; find_all(dlg, "CheckBox", cks)
	for c in cks:
		if c.text == "Only named layers": c.button_pressed = false
	await get_tree().process_frame
	await get_tree().process_frame
	g = _grid(ei)
	print("all columns: ", g.columns)
	ok = ok and g.columns == 33 and _checks(g).size() == 32 * 33 / 2
	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
