@tool
class_name PuppeteerOcclusionDialog
extends ConfirmationDialog
## Asks which layers hide a layer and by how much ("Hide behind other layers..."). Emits [signal chosen] with the picked layer ids
## (empty = remove the occlusion) and the amount.
##
## Editor code: it is not part of an exported game.

signal chosen(layer_ids: Array, amount: float)

var _list: ItemList
var _amount: HSlider
var _amount_label: Label
var _title: Label
var _ids: Array = []


func _init() -> void:
	title = "Hide behind other layers"
	ok_button_text = "Apply"
	var box := VBoxContainer.new()
	box.custom_minimum_size = Vector2(400, 330)
	add_child(box)
	_title = Label.new()
	_title.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_title.custom_minimum_size = Vector2(380, 0)
	box.add_child(_title)
	_list = ItemList.new()
	_list.select_mode = ItemList.SELECT_MULTI
	_list.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_list.custom_minimum_size = Vector2(0, 160)
	box.add_child(_list)
	var row := HBoxContainer.new()
	box.add_child(row)
	var l := Label.new()
	l.text = "Amount"
	row.add_child(l)
	_amount = HSlider.new()
	_amount.min_value = 0.0
	_amount.max_value = 1.0
	_amount.step = 0.01
	_amount.value = 1.0
	_amount.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_amount.value_changed.connect(func(v: float) -> void: _amount_label.text = "%.2f" % v)
	row.add_child(_amount)
	_amount_label = Label.new()
	_amount_label.text = "1.00"
	row.add_child(_amount_label)
	var hint := Label.new()
	hint.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	hint.custom_minimum_size = Vector2(380, 0)
	hint.text = "The layer is hidden where the picked layers are opaque. With nothing picked the occlusion is removed. A slider can change the amount: add a key shape for \"occlusion\" in the Key shapes tab."
	hint.add_theme_font_size_override("font_size", 12)
	box.add_child(hint)
	confirmed.connect(func() -> void: chosen.emit(picked(), amount()))


## Fills the list. [param layers] are [id, display name] pairs, [param current] the ids that are picked now.
func setup(layer_id: String, layers: Array, current: Array, amount_now: float) -> void:
	_title.text = "Layer \"%s\" is hidden where these layers cover it:" % layer_id
	_list.clear()
	_ids.clear()
	for entry: Array in layers:
		_ids.append(entry[0])
		var text := String(entry[0]) if String(entry[1]) == "" or entry[1] == entry[0] else "%s (%s)" % [entry[1], entry[0]]
		_list.add_item(text)
		if current.has(entry[0]):
			_list.select(_list.item_count - 1, false)
	_amount.value = amount_now


func picked() -> Array:
	var out := []
	for i: int in _list.get_selected_items():
		out.append(_ids[i])
	return out


func amount() -> float:
	return _amount.value
