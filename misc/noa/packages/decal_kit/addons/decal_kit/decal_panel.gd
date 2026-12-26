@tool
class_name DecalPanel
extends VBoxContainer
## The "Decal Kit" panel: what to paint with and how. Used by the plugin; it only holds settings.

signal examples_requested

var painting := false
var erase := false
var as_mesh := false
var random_rotation := true
var decal_rotation := 0.0
var decal_size := 0.6
var size_jitter := 0.15
var spacing := 0.25

var _layer: DecalLayer3D
var _style_picker: EditorResourcePicker
var _entry_option: OptionButton
var _info: Label
var _library_entries: Array[DecalEntry] = []


func _init() -> void:
	custom_minimum_size = Vector2(220, 0)
	var title := Label.new()
	title.text = "Decal Kit"
	title.add_theme_font_size_override("font_size", 16)
	add_child(title)
	_info = Label.new()
	_info.text = "Select a DecalLayer3D node."
	_info.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	add_child(_info)
	var paint := CheckButton.new()
	paint.text = "Paint decals"
	paint.toggled.connect(func(on: bool) -> void: painting = on)
	add_child(paint)
	var erase_button := CheckButton.new()
	erase_button.text = "Erase"
	erase_button.toggled.connect(func(on: bool) -> void: erase = on)
	add_child(erase_button)
	var examples := Button.new()
	examples.text = "Use the example library"
	examples.tooltip_text = "Saves the example styles (drawn by code) as res://decal_kit_examples.tres and gives them to the selected layer."
	examples.pressed.connect(func() -> void: examples_requested.emit())
	add_child(examples)
	add_child(_label("Style from the library"))
	_entry_option = OptionButton.new()
	_entry_option.item_selected.connect(_on_entry_selected)
	add_child(_entry_option)
	add_child(_label("or a style file"))
	_style_picker = EditorResourcePicker.new()
	_style_picker.base_type = "DecalStyle"
	add_child(_style_picker)
	add_child(_slider("Size (m)", decal_size, 0.05, 10.0, 0.05, func(v: float) -> void: decal_size = v))
	add_child(_slider("Size jitter", size_jitter, 0.0, 0.9, 0.01, func(v: float) -> void: size_jitter = v))
	add_child(_slider("Spacing while dragging (m)", spacing, 0.02, 5.0, 0.01, func(v: float) -> void: spacing = v))
	var rotate_random := CheckButton.new()
	rotate_random.text = "Random rotation"
	rotate_random.button_pressed = true
	rotate_random.toggled.connect(func(on: bool) -> void: random_rotation = on)
	add_child(rotate_random)
	add_child(_slider("Rotation (degrees)", 0.0, -180.0, 180.0, 1.0, func(v: float) -> void: decal_rotation = v))
	var mesh_check := CheckButton.new()
	mesh_check.text = "Cut as mesh (no decal slot)"
	mesh_check.toggled.connect(func(on: bool) -> void: as_mesh = on)
	add_child(mesh_check)


func set_layer(layer: DecalLayer3D) -> void:
	_layer = layer
	_entry_option.clear()
	_library_entries.clear()
	if layer == null:
		_info.text = "Select a DecalLayer3D node."
		return
	_info.text = "Click on a surface in the 3D view. Drag to paint a line of decals."
	if layer.library != null:
		for entry in layer.library.entries:
			if entry != null and entry.style != null:
				_library_entries.append(entry)
				_entry_option.add_item("%s%s" % [entry.kind, " (%s)" % entry.surface if entry.surface != &"" else ""])
		if not _library_entries.is_empty():
			_entry_option.select(0)


## The style to paint with: the picked file, else the chosen library entry.
func get_style() -> DecalStyle:
	var picked := _style_picker.edited_resource as DecalStyle
	if picked != null:
		return picked
	var index := _entry_option.selected
	if index >= 0 and index < _library_entries.size():
		return _library_entries[index].style
	return null


func _on_entry_selected(_index: int) -> void:
	_style_picker.edited_resource = null


func _label(text: String) -> Label:
	var label := Label.new()
	label.text = text
	return label


func _slider(text: String, value: float, low: float, high: float, step: float, on_change: Callable) -> Control:
	var box := VBoxContainer.new()
	box.add_child(_label(text))
	var slider := HSlider.new()
	slider.min_value = low
	slider.max_value = high
	slider.step = step
	slider.value = value
	slider.value_changed.connect(on_change)
	box.add_child(slider)
	return box
