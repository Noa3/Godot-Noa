@tool
class_name PuppeteerTakePreview
extends PanelContainer
## Two figures side by side: the open figure ("Current") and a result of the AI helper ("Result"), driven by the same sliders, so
## the person can see what changed before accepting. Sliders, one expression and one motion apply to both where the figure has
## them; a slider that only one of them has is marked. Nothing here changes the open figure.
##
## Editor code: it is not part of an exported game.

signal accept_requested
signal close_requested_by_user

var left: PuppeteerFramePicture
var right: PuppeteerFramePicture

var _sliders := {} # id -> HSlider
var _expression: OptionButton
var _motion: OptionButton
var _accept: Button
var _left_choices: Array = [] # [{title, doc} or {title, path}]: what the left view can hold
var _left_title: Label
var _left_pick: OptionButton
var _only_current := {}
var _only_result := {}


## [param take_name] is shown above the result; [param can_accept] shows or hides the Accept button. Call it when the preview is
## already in the scene tree (the figures start their backends there).
func setup(current: PuppeteerDocument, result: PuppeteerDocument, take_name: String, can_accept := true, other_takes := {}) -> void:
	for c in get_children():
		c.queue_free()
	_sliders.clear()
	_left_choices = [{"title": tr("Current"), "doc": current}]
	for name: String in other_takes:
		_left_choices.append({"title": name, "path": String(other_takes[name])})
	var root := VBoxContainer.new()
	add_child(root)
	var views := HBoxContainer.new()
	views.size_flags_vertical = Control.SIZE_EXPAND_FILL
	root.add_child(views)
	left = _add_view(views, tr("Current"), current)
	_left_title = left.get_parent().get_parent().get_child(0) as Label
	right = _add_view(views, take_name, result)
	var controls := HBoxContainer.new()
	root.add_child(controls)
	var scroll := ScrollContainer.new()
	scroll.custom_minimum_size = Vector2(380, 150)
	scroll.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	controls.add_child(scroll)
	var grid := GridContainer.new()
	grid.columns = 2
	grid.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	scroll.add_child(grid)
	var ranges := {}
	var ids: Array[String] = []
	for p: Dictionary in current.document.get("parameters", []):
		ranges[String(p["id"])] = p
		ids.append(String(p["id"]))
	_only_current.clear()
	_only_result.clear()
	for p: Dictionary in result.document.get("parameters", []):
		var id := String(p["id"])
		if not ranges.has(id):
			ranges[id] = p
			ids.append(id)
			_only_result[id] = true
	for id in ids:
		if not (result.document.get("parameters", []) as Array).any(func(p: Dictionary) -> bool: return String(p["id"]) == id):
			_only_current[id] = true
		var p: Dictionary = ranges[id]
		var label := Label.new()
		label.text = id + (tr(" (new)") if _only_result.has(id) else (tr(" (removed)") if _only_current.has(id) else ""))
		label.custom_minimum_size = Vector2(170, 0)
		grid.add_child(label)
		var slider := HSlider.new()
		slider.min_value = float(p["min"])
		slider.max_value = float(p["max"])
		slider.step = 0.01
		slider.value = float(p["default"])
		slider.custom_minimum_size = Vector2(170, 0)
		slider.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		slider.value_changed.connect(func(v: float) -> void: set_parameter(id, v))
		grid.add_child(slider)
		_sliders[id] = slider
	var side := VBoxContainer.new()
	controls.add_child(side)
	if _left_choices.size() > 1:
		_left_pick = OptionButton.new()
		_left_pick.tooltip_text = tr("What the left view shows: the current figure or an earlier result, to compare two results with the same sliders")
		for c: Dictionary in _left_choices:
			_left_pick.add_item(tr("Left: %s") % c["title"])
		_left_pick.item_selected.connect(show_on_left)
		side.add_child(_left_pick)
	_expression = OptionButton.new()
	_expression.add_item(tr("(no expression)"))
	_expression.set_item_metadata(0, "")
	for id in _union(left.figure.get_expressions(), right.figure.get_expressions()):
		_expression.add_item(id)
		_expression.set_item_metadata(_expression.item_count - 1, id)
	_expression.item_selected.connect(func(i: int) -> void: set_expression(String(_expression.get_item_metadata(i))))
	side.add_child(_expression)
	_motion = OptionButton.new()
	_motion.add_item(tr("(no motion)"))
	_motion.set_item_metadata(0, "")
	for id in _union(left.figure.get_motions(), right.figure.get_motions()):
		_motion.add_item(id)
		_motion.set_item_metadata(_motion.item_count - 1, id)
	_motion.item_selected.connect(func(i: int) -> void: play(String(_motion.get_item_metadata(i))))
	side.add_child(_motion)
	var reset := Button.new()
	reset.text = tr("Reset sliders")
	reset.pressed.connect(reset_sliders)
	side.add_child(reset)
	_accept = Button.new()
	_accept.text = tr("Accept this result")
	_accept.tooltip_text = tr("Replace the figure with this result (one Undo step)")
	_accept.visible = can_accept
	_accept.pressed.connect(func() -> void: accept_requested.emit())
	side.add_child(_accept)
	var close := Button.new()
	close.text = tr("Close")
	close.pressed.connect(func() -> void: close_requested_by_user.emit())
	side.add_child(close)


func _add_view(parent: Control, title: String, doc: PuppeteerDocument) -> PuppeteerFramePicture:
	var box := VBoxContainer.new()
	box.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	box.size_flags_vertical = Control.SIZE_EXPAND_FILL
	var label := Label.new()
	label.text = title
	label.add_theme_color_override("font_color", Color(1.0, 0.78, 0.3))
	box.add_child(label)
	var container := SubViewportContainer.new()
	container.stretch = true
	container.custom_minimum_size = Vector2(300, 300)
	container.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	container.size_flags_vertical = Control.SIZE_EXPAND_FILL
	var view := PuppeteerFramePicture.new(doc, Vector2i(300, 300))
	container.add_child(view)
	box.add_child(container)
	parent.add_child(box)
	return view


## Puts another figure into the left view (0 = the current figure, then the other results): it follows the same sliders, expression and motion.
## Returns false if that result cannot be read.
func show_on_left(index: int) -> bool:
	if index < 0 or index >= _left_choices.size():
		return false
	var choice: Dictionary = _left_choices[index]
	if not choice.has("doc"):
		var errors := []
		var loaded := PuppeteerDocument.load_file(String(choice["path"]), errors)
		if loaded == null:
			return false
		choice["doc"] = loaded
	var doc: PuppeteerDocument = choice["doc"]
	left.figure.data = doc.make_figure_data()
	_left_title.text = String(choice["title"])
	if _left_pick != null:
		_left_pick.select(index)
	for id: String in _sliders:
		left.figure.set_parameter(id, (_sliders[id] as HSlider).value)
	set_expression(String(_expression.get_item_metadata(_expression.selected)) if _expression != null and _expression.selected >= 0 else "")
	if _motion != null and _motion.selected > 0:
		play(String(_motion.get_item_metadata(_motion.selected)))
	return true


func _union(a: PackedStringArray, b: PackedStringArray) -> PackedStringArray:
	var out := a.duplicate()
	for x in b:
		if not out.has(x):
			out.append(x)
	return out


## Moves one slider of both figures (and the slider shown).
func set_parameter(id: String, value: float) -> void:
	left.figure.set_parameter(id, value)
	right.figure.set_parameter(id, value)
	if _sliders.has(id) and not is_equal_approx(_sliders[id].value, value):
		_sliders[id].set_value_no_signal(value)


func set_expression(id: String) -> void:
	left.figure.expression = id if left.figure.get_expressions().has(id) else ""
	right.figure.expression = id if right.figure.get_expressions().has(id) else ""


## Plays a motion on the figures that have it ("" stops).
func play(id: String) -> void:
	for fig: PuppeteerFigure in [left.figure, right.figure]:
		if id != "" and fig.get_motions().has(id):
			fig.play_motion(id, true)
		else:
			fig.stop_motion()
	if id == "":
		reset_sliders()


func reset_sliders() -> void:
	for fig: PuppeteerFigure in [left.figure, right.figure]:
		fig.reset_parameters()
	for id: String in _sliders:
		var slider: HSlider = _sliders[id]
		for p: PuppeteerParameter in left.figure.get_parameters() + right.figure.get_parameters():
			if p.id == id:
				slider.set_value_no_signal(p.default_value)
				break


## Opens a preview in its own window (a child of [param host]); returns the preview.
static func open_window(host: Node, current: PuppeteerDocument, result: PuppeteerDocument, take_name: String, can_accept: bool, other_takes := {}) -> PuppeteerTakePreview:
	var window := Window.new()
	window.title = tr_static("Compare with the result")
	window.size = Vector2i(900, 640)
	window.wrap_controls = false
	var preview := PuppeteerTakePreview.new()
	preview.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	host.add_child(window)
	window.add_child(preview)
	preview.setup(current, result, take_name, can_accept, other_takes)
	window.close_requested.connect(window.queue_free)
	preview.close_requested_by_user.connect(window.queue_free)
	if DisplayServer.get_name() == "headless":
		window.show()
	else:
		window.popup_centered()
	return preview


static func tr_static(text: String) -> String:
	return TranslationServer.translate(text)
