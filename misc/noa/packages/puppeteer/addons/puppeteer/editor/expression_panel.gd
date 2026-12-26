@tool
class_name PuppeteerExpressionPanel
extends PuppeteerTimedPanel
## The "Expressions" tab: a look (smile, surprise, sleepy) is a list of slider changes that fades in on top of whatever the
## sliders do. Pose the sliders, make an expression and press "Set from sliders"; "Show" fades it in on the figure.

var _list_expr: ItemList
var _name_edit: LineEdit
var _fade: SpinBox
var _entries: ItemList
var _param: OptionButton
var _blend: OptionButton
var _value: SpinBox
var _status: Label
var _shown := ""


func _init() -> void:
	name = "Expressions"
	_status = Label.new()
	_status.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_status.text = "An expression changes sliders while it is shown. The sliders themselves stay as they are."
	add_child(_status)
	_list_expr = _list(90)
	_list_expr.item_selected.connect(func(_i: int) -> void: _show_selected())
	_name_edit = LineEdit.new()
	_name_edit.placeholder_text = "name, for example happy"
	_row("New", _name_edit, "The name scripts use to show the expression.")
	var row := HBoxContainer.new()
	row.add_child(_button("Add", "Make an empty expression with this name", _on_add))
	row.add_child(_button("Set from sliders", "Replace the entries with the sliders that are not at their default right now", _on_capture))
	row.add_child(_button("Show", "Fade the selected expression in on the figure (it stays until you press Hide)", _on_show))
	row.add_child(_button("Hide", "Fade the expression out", _on_hide))
	row.add_child(_button("Remove", "Remove the selected expression", _on_remove))
	add_child(row)
	_fade = _spin(0.01, 10.0, 0.01, " s")
	_row("Fade time", _fade, "Seconds to fade in and out.")
	_fade.value_changed.connect(func(v: float) -> void:
		if not _building and document != null:
			document.set_expression_fade(_selected_meta(_list_expr), v, "expr_fade"))
	_entries = _list(90)
	_param = OptionButton.new()
	_row("Slider", _param, "A slider this expression changes")
	_blend = OptionButton.new()
	for b in PuppeteerAnimEdits.BLENDS:
		_blend.add_item(b)
	_row("Blend", _blend, "add: add the value. multiply: scale the slider. overwrite: set the slider to the value.")
	_value = _spin(-1000.0, 1000.0, 0.01)
	_row("Value", _value)
	var erow := HBoxContainer.new()
	erow.add_child(_button("Set entry", "Add or change the entry for this slider", _on_set_entry))
	erow.add_child(_button("Remove entry", "Remove the entry for the slider selected in the list", _on_remove_entry))
	add_child(erow)


func refresh() -> void:
	if document == null:
		return
	_building = true
	var keep := _selected_meta(_list_expr)
	_list_expr.clear()
	for e: Dictionary in document.document.get("expressions", []):
		_list_expr.add_item("%s   (%d entries)" % [e["id"], (e["entries"] as Array).size()])
		_list_expr.set_item_metadata(_list_expr.item_count - 1, String(e["id"]))
	_select_by_meta(_list_expr, keep)
	_param_options(_param, _option_id(_param))
	_building = false
	_show_selected()


func _expression() -> Dictionary:
	var id := _selected_meta(_list_expr)
	for e: Dictionary in document.document.get("expressions", []) if document != null else []:
		if String(e["id"]) == id:
			return e
	return {}


func _show_selected() -> void:
	_building = true
	_entries.clear()
	var e := _expression()
	_fade.editable = not e.is_empty()
	if not e.is_empty():
		_fade.value = float(e.get("fade", 0.3))
		for en: Dictionary in e["entries"]:
			_entries.add_item("%s   %s %s" % [en["param"], en["blend"], String.num(float(en["value"]), 3)])
			_entries.set_item_metadata(_entries.item_count - 1, String(en["param"]))
	_building = false


func _on_add() -> void:
	if document == null:
		return
	var id := _name_edit.text.strip_edges().replace(" ", "_")
	if id.is_empty():
		_status.text = "Type a name first."
	elif document.add_expression(id):
		_status.text = "Added %s. Pose the sliders and press \"Set from sliders\"." % id
		_name_edit.text = ""
		_select_by_meta(_list_expr, id)
		_show_selected()
	else:
		_status.text = "An expression called %s exists already." % id


func _on_capture() -> void:
	var id := _selected_meta(_list_expr)
	if document == null or id.is_empty():
		_status.text = "Select an expression first."
		return
	if not document.capture_expression(id, _all_slider_values()):
		_status.text = "Nothing changed (the sliders give the same entries)."
		return
	_status.text = "Entries made from the sliders that are not at their default."


func _on_show() -> void:
	var id := _selected_meta(_list_expr)
	if view != null and id != "":
		_shown = id
		view.figure.expression = id


func _on_hide() -> void:
	if view != null:
		_shown = ""
		view.figure.expression = ""


func _on_remove() -> void:
	var id := _selected_meta(_list_expr)
	if document != null and id != "":
		document.remove_expression(id)


func _on_set_entry() -> void:
	var id := _selected_meta(_list_expr)
	if document != null and id != "" and _blend.selected >= 0:
		document.set_expression_entry(id, _option_id(_param), _blend.get_item_text(_blend.selected), _value.value)


func _on_remove_entry() -> void:
	var id := _selected_meta(_list_expr)
	var p := _selected_meta(_entries)
	if document != null and id != "" and p != "":
		document.remove_expression_entry(id, p)
