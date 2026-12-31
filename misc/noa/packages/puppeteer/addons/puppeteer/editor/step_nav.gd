@tool
class_name PuppeteerStepNav
extends VBoxContainer
## The navigation of the Studio's side panel: four steps (Layers, Rig, Motion, Test), each with the sections it holds, and two
## side buttons (Notes, AI helper). It only decides which page of the [TabContainer] is shown; the pages are made by the Studio.
##
## A step with one section shows no section row. Selecting a page that belongs to no step button (Notes, AI helper) highlights
## its side button.

signal page_selected(page: Control)

var _tabs: TabContainer
var _step_group := ButtonGroup.new()
var _section_group := ButtonGroup.new()
var _step_row := HBoxContainer.new()
var _section_row := HBoxContainer.new()
var _section_box := HBoxContainer.new()
var _side_box := HBoxContainer.new()
var _steps: Array = [] # {id, button, sections: [{title, page, button}]}
var _side: Array = [] # {page, button}
var _current_step := -1
var _building := false


func _init() -> void:
	add_theme_constant_override("separation", 4)
	_step_row.add_theme_constant_override("separation", 2)
	add_child(_step_row)
	_section_row.add_theme_constant_override("separation", 2)
	_section_box.add_theme_constant_override("separation", 2)
	_section_box.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_section_row.add_child(_section_box)
	_side_box.add_theme_constant_override("separation", 2)
	_section_row.add_child(_side_box)
	add_child(_section_row)


func setup(tabs: TabContainer) -> void:
	_tabs = tabs
	_tabs.tabs_visible = false


## A step with its sections: [param sections] is a list of [title, page].
func add_step(id: String, title: String, tip: String, icon: Texture2D, sections: Array) -> void:
	var b := Button.new()
	b.text = title
	b.icon = icon
	b.tooltip_text = tip
	b.toggle_mode = true
	b.button_group = _step_group
	b.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	b.expand_icon = false
	var index := _steps.size()
	b.pressed.connect(func() -> void: _select_step(index, 0))
	_step_row.add_child(b)
	var entry := {"id": id, "button": b, "sections": []}
	for s: Array in sections:
		(entry["sections"] as Array).append({"title": s[0], "page": s[1], "button": null})
	_steps.append(entry)


## A button at the side of the section row that opens one page (Notes, AI helper).
func add_side(title: String, tip: String, icon: Texture2D, page: Control) -> void:
	var b := Button.new()
	b.text = title
	b.icon = icon
	b.tooltip_text = tip
	b.toggle_mode = true
	b.flat = true
	b.button_group = _step_group
	b.pressed.connect(func() -> void: _show_page(page))
	_side_box.add_child(b)
	_side.append({"page": page, "button": b})


func step_ids() -> Array:
	return _steps.map(func(s: Dictionary) -> String: return s["id"])


## The ids of the step buttons that look pressed (exactly one, or none while a side page is shown).
func active_steps() -> Array:
	return _steps.filter(func(st: Dictionary) -> bool: return (st["button"] as Button).button_pressed).map(func(st: Dictionary) -> String: return st["id"])


func current_step() -> String:
	return String(_steps[_current_step]["id"]) if _current_step >= 0 else ""


func select(step_id: String, section := 0) -> void:
	for i in _steps.size():
		if _steps[i]["id"] == step_id:
			_select_step(i, section)
			return


## Shows [param page] wherever it lives (a section of a step, or a side button).
func show_page(page: Control) -> void:
	for i in _steps.size():
		var sections: Array = _steps[i]["sections"]
		for j in sections.size():
			if sections[j]["page"] == page:
				_select_step(i, j)
				return
	_show_page(page)


func current_page() -> Control:
	return _tabs.get_current_tab_control()


func _select_step(index: int, section: int) -> void:
	if _building:
		return
	_building = true
	_current_step = index
	var step: Dictionary = _steps[index]
	# set_pressed_no_signal does not unpress the other buttons of a ButtonGroup: exactly one step is shown as active
	for i in _steps.size():
		(_steps[i]["button"] as Button).set_pressed_no_signal(i == index)
	for c in _section_box.get_children():
		_section_box.remove_child(c)
		c.queue_free()
	var sections: Array = step["sections"]
	for j in sections.size():
		var sec: Dictionary = sections[j]
		var sb := Button.new()
		sb.text = String(sec["title"])
		sb.toggle_mode = true
		sb.flat = true
		sb.button_group = _section_group
		sb.set_pressed_no_signal(j == section)
		var page: Control = sec["page"]
		sb.pressed.connect(func() -> void: _show_page(page))
		_section_box.add_child(sb)
		sec["button"] = sb
	_section_box.visible = sections.size() > 1
	for s: Dictionary in _side:
		(s["button"] as Button).set_pressed_no_signal(false)
	_building = false
	_show_page(sections[clampi(section, 0, sections.size() - 1)]["page"])


func _show_page(page: Control) -> void:
	var is_side := false
	for s: Dictionary in _side:
		var on: bool = s["page"] == page
		(s["button"] as Button).set_pressed_no_signal(on)
		is_side = is_side or on
	if is_side:
		for st: Dictionary in _steps:
			(st["button"] as Button).set_pressed_no_signal(false)
		_current_step = -1
	_tabs.current_tab = page.get_index()
	page_selected.emit(page)
