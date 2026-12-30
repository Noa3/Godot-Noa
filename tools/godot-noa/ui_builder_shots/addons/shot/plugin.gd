@tool
extends EditorPlugin

var step := 0
var dock: Node

func _enter_tree():
	get_tree().create_timer(6.0).timeout.connect(_run)

func _find(n: Node, cls: String) -> Node:
	if n.get_class() == cls:
		return n
	for c in n.get_children():
		var r := _find(c, cls)
		if r:
			return r
	return null

func _collect(n: Node, cls: String, out: Array) -> void:
	if n.get_class() == cls:
		out.append(n)
	for c in n.get_children():
		_collect(c, cls, out)

func _find_button(n: Node, text: String) -> Button:
	if n is Button and n.text == text:
		return n
	for c in n.get_children():
		var r := _find_button(c, text)
		if r:
			return r
	return null

func _find_menu(n: Node) -> PopupMenu:
	if n is PopupMenu:
		for i in n.item_count:
			if n.get_item_text(i).begins_with("UI Builder"):
				return n
	for c in n.get_children(true):
		var r := _find_menu(c)
		if r:
			return r
	return null

func _ensure_dir() -> void:
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path("user://shots"))

func _shot(name: String) -> void:
	await get_tree().create_timer(1.0).timeout
	_ensure_dir()
	var vp: Viewport = dock.get_viewport()
	var img := vp.get_texture().get_image()
	img.save_png("user://shots/%s.png" % name)
	print("shot ", name, " ", img.get_size())

func _run():
	var base := EditorInterface.get_base_control()
	var menu := _find_menu(base)
	if menu == null:
		printerr("no menu entry")
		get_tree().quit(1)
		return
	for i in menu.item_count:
		if menu.get_item_text(i).begins_with("UI Builder"):
			menu.id_pressed.emit(menu.get_item_id(i))
	await get_tree().create_timer(1.0).timeout
	dock = _find(base, "UIBuilderDock")
	if dock == null:
		printerr("no dock")
		get_tree().quit(1)
		return
	dock.float_window()
	await get_tree().create_timer(1.0).timeout
	var w: Window = dock.get_window()
	print("window ", w, " ", w.size)
	w.size = Vector2i(1700, 950)
	await _shot("01_empty")
	dock.open_asset("res://ui/main.uxml")
	await _shot("02_opened")
	dock.select_node(2)
	await _shot("03_selected")
	dock.show_tab(1)
	await _shot("04_uxml")
	dock.show_tab(2)
	await _shot("05_uss")
	dock.show_tab(0)
	var idx: int = dock.add_element("Button")
	dock.set_attribute(idx, "text", "Added button")
	dock.set_style_property(idx, "background-color", "#aa3333")
	await _shot("06_added")
	# Click picking.
	var overlay: Control = _find(base, "UIBuilderOverlay")
	var ev := InputEventMouseButton.new()
	ev.button_index = MOUSE_BUTTON_LEFT
	ev.pressed = true
	var p: Vector2 = overlay.get_global_rect().position + overlay.size * Vector2(0.12, 0.047)
	ev.position = p
	ev.global_position = p
	w.push_input(ev)
	await _shot("07_clicked")
	print("selected after click: ", dock.get_selected_node(), " expected 3")
	var before: String = dock.get_uxml_text()
	dock.delete_selected()
	print("deleted, changed: ", dock.get_uxml_text() != before, " sel ", dock.get_selected_node())
	dock.undo()
	print("undo restored: ", dock.get_uxml_text() == before)
	dock.redo()
	dock.undo()
	dock.select_node(4)
	dock.duplicate_selected()
	await _shot("08_duplicated")
	# USS live edit.
	var edits: Array = []
	_collect(base, "CodeEdit", edits)
	var uss: CodeEdit = edits[1]
	print("code edits: ", edits.size(), " uss starts: ", uss.text.substr(0, 20).replace("\n", " "))
	dock.show_tab(2)
	uss.text = uss.text.replace("#d4a73c", "#33cc99")
	uss.text_changed.emit()
	await get_tree().create_timer(1.0).timeout
	await _shot("09a_uss_tab")
	dock.show_tab(0)
	await _shot("09_uss_live")
	# Broken UXML text must not replace the model, and must show an error.
	dock.show_tab(1)
	var uxml: CodeEdit = edits[0]
	var good := uxml.text
	uxml.text = good.replace("</ui:UXML>", "")
	var apply: Button = _find_button(base, "Apply")
	apply.pressed.emit()
	await _shot("10_uxml_error")
	print("model kept after bad apply: ", dock.get_uxml_text() == good)
	# Broken USS shows the line.
	dock.show_tab(2)
	uss.text = uss.text + "\n.bad { width: banana; }\n"
	uss.text_changed.emit()
	await get_tree().create_timer(1.0).timeout
	await _shot("11_uss_error")
	# Save and reopen.
	dock.show_tab(0)
	print("save: ", dock.save())
	var f := FileAccess.open("res://ui/main.uxml", FileAccess.READ)
	var saved := f.get_as_text()
	print("saved has added button: ", saved.contains("Added button"), " dirty: ", dock.is_dirty())
	dock.open_asset("res://ui/main.uxml")
	await _shot("12_reopened")
	print("roundtrip equal: ", dock.get_uxml_text() == saved)
	# New file.
	dock.new_file()
	var nb: int = dock.add_element("Label")
	dock.set_attribute(nb, "text", "Hello")
	var box: int = dock.add_element("VisualElement", 0)
	dock.add_element("Button", box)
	await _shot("13_new")
	print(dock.get_uxml_text())
	get_tree().quit()
