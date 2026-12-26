@tool
extends EditorPlugin

func _enter_tree():
	var t := Timer.new()
	t.wait_time = 4.0
	t.one_shot = true
	add_child(t)
	t.timeout.connect(_go)
	t.start()

var shot_win: Window = null

func _shot(name: String) -> void:
	await get_tree().create_timer(1.0).timeout
	var vp: Viewport = shot_win if shot_win else EditorInterface.get_base_control().get_viewport()
	vp.get_texture().get_image().save_png("/tmp/se_%s.png" % name)

func _find(node: Node, cls: String, text: String = "") -> Array:
	var out := []
	for n in node.find_children("*", cls, true, false):
		if text == "" or ("text" in n and n.text == text):
			out.append(n)
	return out

func _go():
	var ok := true
	if EditorInterface.get_edited_scene_root() == null:
		EditorInterface.open_scene_from_path("res://main.tscn")
		await get_tree().create_timer(2.0).timeout
	var cm = ClassDB.instantiate("SpriteEditorContextMenu")
	cm.open_editor({"selected_files": PackedStringArray(["res://sheet.png"])})
	await get_tree().create_timer(1.0).timeout
	var base := EditorInterface.get_base_control()
	var dlgs := _find(base, "ConfirmationDialog")
	var win: Node = null
	for d in dlgs:
		if str(d.title).begins_with("Sprite Editor"):
			win = d
	print("window found: ", win != null)
	if win == null:
		get_tree().quit()
		return
	shot_win = win
	await _shot("1_empty")
	# Automatic slicing through the real dialog.
	var b = _find(win, "Button", "Slice Automatically...")[0]
	b.pressed.emit()
	await get_tree().create_timer(0.5).timeout
	var auto_dlg: ConfirmationDialog = null
	for d in _find(win, "ConfirmationDialog"):
		if d.title == "Slice Automatically":
			auto_dlg = d
	auto_dlg.get_ok_button().pressed.emit()
	await get_tree().create_timer(0.5).timeout
	var list: ItemList = _find(win, "ItemList")[0]
	print("slices after auto: ", list.item_count)
	ok = ok and list.item_count == 4
	# Mouse: create, resize and move a slice by dragging in the canvas.
	var cvs: Control = null
	for c in win.find_children("*", "Control", true, false):
		if c.get_class() == "SpriteEditorCanvas":
			cvs = c
	print("canvas found: ", cvs != null, " gpos ", cvs.global_position, " size ", cvs.size)
	var gp := cvs.global_position
	var sz := cvs.size
	# Image is 128x64, zoom = floor(min((w-24)/128,(h-24)/64)), centered.
	var z := floorf(minf((sz.x - 24.0) / 128.0, (sz.y - 24.0) / 64.0))
	var org := gp + (sz - Vector2(128, 64) * z) * 0.5
	var px := func(x: float, y: float) -> Vector2: return org + Vector2(x, y) * z
	var drag := func(a: Vector2, b: Vector2) -> void:
		var ev := InputEventMouseButton.new()
		ev.button_index = MOUSE_BUTTON_LEFT
		ev.pressed = true
		ev.position = a
		ev.global_position = a
		win.push_input(ev)
		var mv := InputEventMouseMotion.new()
		mv.position = (a + b) * 0.5
		mv.global_position = mv.position
		mv.button_mask = MOUSE_BUTTON_MASK_LEFT
		win.push_input(mv)
		mv = InputEventMouseMotion.new()
		mv.position = b
		mv.global_position = b
		mv.button_mask = MOUSE_BUTTON_MASK_LEFT
		win.push_input(mv)
		var up := InputEventMouseButton.new()
		up.button_index = MOUSE_BUTTON_LEFT
		up.pressed = false
		up.position = b
		up.global_position = b
		win.push_input(up)
	drag.call(px.call(100, 45), px.call(120, 60))
	await get_tree().create_timer(0.3).timeout
	print("slices after create: ", list.item_count)
	ok = ok and list.item_count == 5
	var nsl = _find(win, "SpinBox")
	var posx: SpinBox = nsl[0]
	var sizex: SpinBox = nsl[2]
	var sizey: SpinBox = nsl[3]
	print("created rect: ", posx.value, ",", nsl[1].value, " ", sizex.value, "x", sizey.value)
	ok = ok and absf(posx.value - 100) <= 1 and absf(sizex.value - 20) <= 1 and absf(sizey.value - 15) <= 1
	# Resize: drag the right edge (x=120) by +6 px.
	drag.call(px.call(120, 52), px.call(126, 52))
	await get_tree().create_timer(0.3).timeout
	print("after resize width: ", sizex.value)
	ok = ok and absf(sizex.value - 26) <= 1
	# Move: drag from inside by -10 px in x.
	drag.call(px.call(110, 52), px.call(100, 52))
	await get_tree().create_timer(0.3).timeout
	print("after move x: ", posx.value)
	ok = ok and absf(posx.value - 90) <= 1
	# Undo and redo through the window's buttons.
	var undo_btn = _find(win, "Button", "Undo")[0]
	var redo_btn = _find(win, "Button", "Redo")[0]
	undo_btn.pressed.emit()
	await get_tree().create_timer(0.2).timeout
	print("undo move: x=", posx.value, " w=", sizex.value)
	ok = ok and absf(posx.value - 100) <= 1 and absf(sizex.value - 26) <= 1
	undo_btn.pressed.emit()
	await get_tree().create_timer(0.2).timeout
	print("undo resize: w=", sizex.value)
	ok = ok and absf(sizex.value - 20) <= 1
	undo_btn.pressed.emit()
	await get_tree().create_timer(0.2).timeout
	print("undo create: slices=", list.item_count)
	ok = ok and list.item_count == 4
	redo_btn.pressed.emit()
	redo_btn.pressed.emit()
	redo_btn.pressed.emit()
	await get_tree().create_timer(0.2).timeout
	print("redo x3: slices=", list.item_count, " x=", posx.value, " w=", sizex.value)
	ok = ok and list.item_count == 5 and absf(posx.value - 90) <= 1 and absf(sizex.value - 26) <= 1
	print("undo disabled after full redo? redo btn disabled: ", redo_btn.disabled)
	ok = ok and redo_btn.disabled
	# Select the second slice, go to Pivot & Borders, generate the outline.
	list.select(1)
	list.item_selected.emit(1)
	var detail = _find(win, "Button", "Pivot & Borders")[0]
	detail.pressed.emit()
	await get_tree().create_timer(0.3).timeout
	var gen = _find(win, "Button", "Generate Outline for All")[0]
	gen.pressed.emit()
	# Set a pivot through the preset and a border through the spin boxes.
	var presets: OptionButton = _find(win, "OptionButton")[0]
	presets.select(7) # Bottom
	presets.item_selected.emit(7)
	var spins := _find(win, "SpinBox")
	await _shot("2_detail")
	# Add sprite with collision.
	var coll: CheckBox = _find(win, "CheckBox", "With collision from outline")[0]
	coll.button_pressed = true
	var add = _find(win, "Button", "Add Sprite to Scene")[0]
	print("add sprite enabled: ", not add.disabled)
	add.pressed.emit()
	await get_tree().create_timer(0.5).timeout
	var root := EditorInterface.get_edited_scene_root()
	print("scene children: ", root.get_child_count())
	for c in root.get_children():
		print("  ", c.name, " ", c.get_class(), " owner ok: ", c.owner == root)
		for cc in c.get_children():
			print("    ", cc.name, " ", cc.get_class(), " owner ok: ", cc.owner == root)
	ok = ok and root.get_child_count() == 1 and root.get_child(0) is StaticBody2D
	# Apply (save).
	win.get_ok_button().pressed.emit()
	await get_tree().create_timer(1.0).timeout
	var sheet = load("res://sheet.sheet.tres")
	print("saved sheet: ", sheet != null)
	if sheet:
		print("saved slices: ", sheet.get_slice_count())
		var s1 = sheet.get_slice(1)
		print("slice1 pivot ", s1.pivot, " rect ", s1.rect, " outline pts ", s1.outline.size())
		ok = ok and sheet.get_slice_count() == 5 and s1.pivot == Vector2(0.5, 1.0) and s1.outline.size() >= 3
	else:
		ok = false
	print("RESULT ", "PASS" if ok else "FAIL")
	get_tree().quit()
