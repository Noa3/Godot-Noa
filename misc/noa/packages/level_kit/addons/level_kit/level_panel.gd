@tool
class_name LevelPanel
extends ScrollContainer
## The Level Kit panel on the right of the 3D editor: selection mode, operations on the selection, moving
## by numbers, and the surface (material slot and texture placement) of the selected faces.

signal bake_requested
signal unique_requested

var session: LevelEditSession

var _mode_buttons: Array[Button] = []
var _status: Label
var _snap: SpinBox
var _amount: SpinBox
var _fraction: SpinBox
var _weld: SpinBox
var _individually: CheckBox
var _move := [null, null, null]
var _slot: SpinBox
var _offset := [null, null]
var _scale := [null, null]
var _rotation: SpinBox
var _uv_mode: OptionButton
var _smooth: SpinBox
var _surface_box: Control
var _fill_guard := false


func _init() -> void:
	name = "Level Kit"
	custom_minimum_size = Vector2(230, 0)
	horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED


func setup(edit_session: LevelEditSession) -> void:
	session = edit_session
	var root := VBoxContainer.new()
	root.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	add_child(root)
	var title := Label.new()
	title.text = "Level Kit"
	title.add_theme_font_size_override("font_size", 16)
	root.add_child(title)

	var modes := HBoxContainer.new()
	var group := ButtonGroup.new()
	var names := ["Object", "Vertex", "Edge", "Face"]
	var tips := ["Edit the block as a node (key 0)", "Select vertices (key 1)", "Select edges (key 2)", "Select faces (key 3)"]
	for i in 4:
		var b := Button.new()
		b.text = names[i]
		b.toggle_mode = true
		b.button_group = group
		b.tooltip_text = tips[i]
		b.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		b.pressed.connect(_on_mode.bind(i - 1))
		modes.add_child(b)
		_mode_buttons.append(b)
	_mode_buttons[0].button_pressed = true
	root.add_child(modes)
	_status = Label.new()
	_status.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	root.add_child(_status)

	root.add_child(_row([_button("All", func() -> void: _select(func(m: LevelMesh) -> void: session.selection.select_all(m))),
			_button("None", func() -> void: _select(func(_m: LevelMesh) -> void: session.selection.clear())),
			_button("Invert", func() -> void: _select(func(m: LevelMesh) -> void: session.selection.invert(m))),
			_button("Grow", func() -> void: _select(func(m: LevelMesh) -> void: session.selection.grow(m)))]))
	_snap = _spin(0.0, 10.0, 0.05, 0.0, "m")
	_snap.tooltip_text = "Snap handle moves to this step. 0 turns snapping off."
	_snap.value_changed.connect(func(v: float) -> void: session.snap_step = v)
	root.add_child(_labeled("Snap", _snap))

	root.add_child(_header("Edit"))
	_amount = _spin(-100.0, 100.0, 0.05, 0.5, "m")
	root.add_child(_labeled("Amount", _amount))
	_individually = CheckBox.new()
	_individually.text = "Extrude faces one by one"
	root.add_child(_individually)
	root.add_child(_row([_button("Extrude", func() -> void: session.extrude(_amount.value, _individually.button_pressed), "Faces: push out (negative: in)"),
			_button("Inset", func() -> void: session.inset(_amount.value), "Faces: shrink with a ring around")]))
	root.add_child(_row([_button("Bevel", func() -> void: session.bevel(_amount.value), "Edges: cut off with a flat strip"),
			_button("Subdivide", func() -> void: session.subdivide(), "Faces: split into smaller faces")]))
	_fraction = _spin(0.05, 0.95, 0.05, 0.5, "")
	root.add_child(_labeled("Cut at", _fraction))
	root.add_child(_row([_button("Loop Cut", func() -> void: session.loop_cut(_fraction.value), "Edge: cut a ring through the quads around it"),
			_button("Delete", func() -> void: session.delete_selected(), "Delete the selected faces (Delete key)"),
			_button("Flip", func() -> void: session.flip(), "Turn the selected faces around")]))
	_weld = _spin(0.0001, 10.0, 0.001, 0.01, "m")
	root.add_child(_labeled("Weld", _weld))
	root.add_child(_button("Weld Vertices", func() -> void: session.weld(_weld.value), "Join vertices closer than this distance"))

	root.add_child(_header("Move by"))
	var move_row := HBoxContainer.new()
	for i in 3:
		_move[i] = _spin(-1000.0, 1000.0, 0.05, 0.0, "")
		_move[i].size_flags_horizontal = Control.SIZE_EXPAND_FILL
		_move[i].tooltip_text = "XYZ"[i]
		move_row.add_child(_move[i])
	root.add_child(move_row)
	root.add_child(_button("Move Selection", func() -> void: session.move_by(Vector3(_move[0].value, _move[1].value, _move[2].value))))

	_surface_box = VBoxContainer.new()
	root.add_child(_surface_box)
	_surface_box.add_child(_header("Surface (selected faces)"))
	_slot = _spin(0, 31, 1, 0, "")
	_slot.value_changed.connect(func(v: float) -> void: _apply(func() -> void: session.set_material_slot(int(v))))
	_surface_box.add_child(_labeled("Material slot", _slot))
	var offset_row := HBoxContainer.new()
	for i in 2:
		_offset[i] = _spin(-1000.0, 1000.0, 0.05, 0.0, "")
		_offset[i].size_flags_horizontal = Control.SIZE_EXPAND_FILL
		_offset[i].value_changed.connect(func(_v: float) -> void: _apply(_push_surface.bind({"offset": Vector2(_offset[0].value, _offset[1].value)})))
		offset_row.add_child(_offset[i])
	_surface_box.add_child(_labeled("Offset", offset_row))
	var scale_row := HBoxContainer.new()
	for i in 2:
		_scale[i] = _spin(-1000.0, 1000.0, 0.05, 1.0, "")
		_scale[i].size_flags_horizontal = Control.SIZE_EXPAND_FILL
		_scale[i].tooltip_text = "Repeats per meter, negative mirrors"
		_scale[i].value_changed.connect(func(_v: float) -> void: _apply(_push_surface.bind({"scale": Vector2(_scale[0].value, _scale[1].value)})))
		scale_row.add_child(_scale[i])
	_surface_box.add_child(_labeled("Scale", scale_row))
	_rotation = _spin(-360.0, 360.0, 1.0, 0.0, "°")
	_rotation.value_changed.connect(func(v: float) -> void: _apply(_push_surface.bind({"rotation": v})))
	_surface_box.add_child(_labeled("Rotation", _rotation))
	_uv_mode = OptionButton.new()
	_uv_mode.add_item("World aligned", LevelMesh.UV_WORLD)
	_uv_mode.add_item("Along face edge", LevelMesh.UV_FACE)
	_uv_mode.item_selected.connect(func(i: int) -> void: _apply(_push_surface.bind({"mode": _uv_mode.get_item_id(i)})))
	_surface_box.add_child(_labeled("Direction", _uv_mode))
	_smooth = _spin(0, 31, 1, 0, "")
	_smooth.tooltip_text = "0 = flat. Faces with the same number that share vertices are shaded smooth."
	_smooth.value_changed.connect(func(v: float) -> void: _apply(_push_surface.bind({"smooth": int(v)})))
	_surface_box.add_child(_labeled("Smoothing", _smooth))
	_surface_box.add_child(_row([_button("Fit", func() -> void: session.fit_texture(), "Cover each face once"),
			_button("Reset", func() -> void: session.reset_texture()),
			_button("Copy", func() -> void: session.copy_from_active(), "Give the other selected faces the active face's material and texture")]))

	root.add_child(_header("Block"))
	root.add_child(_button("Make Mesh Unique", func() -> void: unique_requested.emit(), "Copy the mesh data so editing this block leaves duplicates alone"))
	root.add_child(_button("Bake Block", func() -> void: bake_requested.emit(), "Replace this block with plain nodes (Ctrl+Z undoes)"))
	refresh()


func _button(text: String, action: Callable, tip := "") -> Button:
	var b := Button.new()
	b.text = text
	b.tooltip_text = tip
	b.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	b.pressed.connect(action)
	return b


func _row(items: Array) -> HBoxContainer:
	var row := HBoxContainer.new()
	for item: Control in items:
		row.add_child(item)
	return row


func _header(text: String) -> Label:
	var l := Label.new()
	l.text = text
	l.add_theme_color_override("font_color", Color(1.0, 0.78, 0.25))
	return l


func _labeled(text: String, control: Control) -> HBoxContainer:
	var row := HBoxContainer.new()
	var l := Label.new()
	l.text = text
	l.custom_minimum_size = Vector2(86, 0)
	row.add_child(l)
	control.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	row.add_child(control)
	return row


func _spin(min_value: float, max_value: float, step: float, value: float, suffix: String) -> SpinBox:
	var s := SpinBox.new()
	s.min_value = min_value
	s.max_value = max_value
	s.step = step
	s.value = value
	s.suffix = suffix
	s.allow_greater = true
	s.allow_lesser = true
	return s


func _on_mode(mode: int) -> void:
	session.set_mode(mode)


func _select(change: Callable) -> void:
	var m := session.mesh()
	if m != null and session.sub_object_mode():
		change.call(m)
		session.changed.emit()


func _apply(change: Callable) -> void:
	if not _fill_guard:
		change.call()


func _push_surface(values: Dictionary) -> void:
	session.set_surface(values)


## Makes the buttons and fields show the current state.
func refresh() -> void:
	if session == null:
		return
	var sub := session.sub_object_mode()
	var names := ["vertices", "edges", "faces"]
	if session.block == null:
		_status.text = "Select a Level Block."
	elif not sub:
		_status.text = "Object mode: the block is moved like any node. Pick Vertex, Edge or Face (keys 1, 2, 3) to edit its mesh."
	else:
		var count := session.selection.count()
		var noun: String = String(names[session.selection.mode]).trim_suffix("s") if count == 1 else names[session.selection.mode]
		_status.text = "%d %s selected. Click to pick, Shift+click toggles, drag a box to select more, Delete removes faces." % [count, noun]
	var index := 0 if not sub else int(session.selection.mode) + 1
	if not _mode_buttons.is_empty() and not _mode_buttons[index].button_pressed:
		_mode_buttons[index].set_pressed_no_signal(true)
	_surface_box.visible = sub and session.selection.mode == LevelSelection.Mode.FACE
	var m := session.mesh()
	var f := session.selection.active_face
	if m != null and f >= 0 and f < m.faces.size():
		_fill_guard = true
		_slot.value = m.face_material[f]
		_offset[0].value = m.face_uv_offset[f].x
		_offset[1].value = m.face_uv_offset[f].y
		_scale[0].value = m.face_uv_scale[f].x
		_scale[1].value = m.face_uv_scale[f].y
		_rotation.value = m.face_uv_rotation[f]
		_uv_mode.select(_uv_mode.get_item_index(m.face_uv_mode[f]))
		_smooth.value = m.face_smooth[f]
		_fill_guard = false
