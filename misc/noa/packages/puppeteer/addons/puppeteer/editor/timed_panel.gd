@tool
class_name PuppeteerTimedPanel
extends VBoxContainer
## Common parts of the Studio tabs for spring physics, expressions and motions: they all show a list of things in the
## document, edit one of them through [PuppeteerDocument] (each change is one undo step), and use the sliders as input.
## Editor code: it is not part of an exported game.

## Wanted: the slider positions for a list of parameter ids (Callable(Array) -> Array of float).
var values_of: Callable
## Wanted: moves a slider (Callable(param_id: String, value: float)).
var set_slider: Callable
var document: PuppeteerDocument
var view: PuppeteerStudioView

var _building := false


## Called by the Studio whenever the document changed. Subclasses rebuild what they show.
func refresh() -> void:
	pass


func _all_slider_values() -> Dictionary:
	var out := {}
	if document == null:
		return out
	var ids := []
	for p: Dictionary in document.document.get("parameters", []):
		ids.append(String(p["id"]))
	var vals: Array = values_of.call(ids)
	for i in ids.size():
		out[ids[i]] = float(vals[i])
	return out


func _param_options(o: OptionButton, keep := "") -> void:
	o.clear()
	if document == null:
		return
	for p: Dictionary in document.document.get("parameters", []):
		o.add_item(String(p.get("name", p["id"])))
		o.set_item_metadata(o.item_count - 1, String(p["id"]))
		if String(p["id"]) == keep:
			o.select(o.item_count - 1)
	if o.selected < 0 and o.item_count > 0:
		o.select(0)


func _option_id(o: OptionButton) -> String:
	if o.selected < 0 or o.get_item_metadata(o.selected) == null:
		return ""
	return String(o.get_item_metadata(o.selected))


func _button(text: String, tip: String, callback: Callable) -> Button:
	var b := Button.new()
	b.text = text
	b.tooltip_text = tip
	b.pressed.connect(callback)
	return b


func _row(label_text: String, control: Control, tip := "") -> HBoxContainer:
	var row := HBoxContainer.new()
	var label := Label.new()
	label.text = label_text
	label.custom_minimum_size = Vector2(100, 0)
	label.tooltip_text = tip
	row.add_child(label)
	control.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	control.tooltip_text = tip
	row.add_child(control)
	add_child(row)
	return row


func _spin(min_v: float, max_v: float, step: float, suffix := "") -> SpinBox:
	var s := SpinBox.new()
	s.min_value = min_v
	s.max_value = max_v
	s.step = step
	s.suffix = suffix
	s.allow_greater = false
	return s


func _list(min_height := 80, parent: Control = null, fit_content := false) -> ItemList:
	var l := ItemList.new()
	l.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	l.custom_minimum_size = Vector2(0, min_height)
	if fit_content:
		l.auto_height = true # as high as its items: the page has one scroll area, not one per list
	(parent if parent != null else self).add_child(l)
	return l


func _select_by_meta(l: ItemList, id: String) -> void:
	for i in l.item_count:
		if String(l.get_item_metadata(i)) == id:
			l.select(i)
			return


func _selected_meta(l: ItemList) -> String:
	var sel := l.get_selected_items()
	return String(l.get_item_metadata(sel[0])) if not sel.is_empty() else ""
