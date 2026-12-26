@tool
class_name PuppeteerKeyPanel
extends VBoxContainer
## The "Key shapes" tab of the Studio. Pick what is selected (a part, a mesh or a warp), the one or two parameters that drive
## it and the property to change; then put the sliders where the shape should be and either move vertices or lattice points
## with the mouse (property "offsets") or type the value (the other properties). The first change at a slider position makes
## a key there; between keys the figure blends linearly.
##
## The panel only reads sliders through [member values_of] and calls [PuppeteerDocument]; it never changes the figure itself.
## Editor code: it is not part of an exported game.

## Wanted: the slider positions for a list of parameter ids (Callable(Array) -> Array of float).
var values_of: Callable
## Wanted: moves a slider (Callable(param_id: String, value: float)).
var set_slider: Callable

var document: PuppeteerDocument
var view: PuppeteerStudioView
var node_id := ""

var _param_a: OptionButton
var _param_b: OptionButton
var _property: OptionButton
var _mouse: CheckButton
var _info: Label
var _status: Label
var _value_box: HBoxContainer
var _keys_a: ItemList
var _keys_b: ItemList
var _spins: Array[SpinBox] = []
var _building := false


func _init() -> void:
	name = "Key shapes"
	_info = Label.new()
	_info.text = "Select a part in the tree."
	add_child(_info)
	_param_a = _option("Parameter", "The slider that drives the shape")
	_param_b = _option("and a second one", "Optional: a shape that depends on two sliders at once (for example head turn and nod)")
	_property = _option("Property", "What the key shape changes")
	_mouse = CheckButton.new()
	_mouse.text = "Move points with the mouse"
	_mouse.tooltip_text = "Show handles on the vertices of a mesh (or the points of a warp). Drag them, or drag a box to select several."
	_mouse.toggled.connect(func(_on: bool) -> void: _update_handles())
	add_child(_mouse)
	_value_box = HBoxContainer.new()
	add_child(_value_box)
	var row := HBoxContainer.new()
	add_child(row)
	row.add_child(_button("Add key here", "Make a key at the current slider positions (it starts with the shape the figure has there)", _on_add_key))
	row.add_child(_button("Remove key", "Remove the key selected in the list below", _on_remove_key))
	row.add_child(_button("Remove all", "Remove this key shape completely", _on_remove_all))
	_status = Label.new()
	_status.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	add_child(_status)
	var lists := HBoxContainer.new()
	lists.size_flags_vertical = Control.SIZE_EXPAND_FILL
	add_child(lists)
	_keys_a = _list(lists)
	_keys_b = _list(lists)


func _option(label_text: String, tip: String) -> OptionButton:
	var row := HBoxContainer.new()
	var label := Label.new()
	label.text = label_text
	label.custom_minimum_size = Vector2(110, 0)
	label.tooltip_text = tip
	row.add_child(label)
	var o := OptionButton.new()
	o.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	o.clip_text = true
	o.custom_minimum_size = Vector2(120, 0)
	o.tooltip_text = tip
	o.item_selected.connect(func(_i: int) -> void:
		if not _building:
			refresh())
	row.add_child(o)
	add_child(row)
	return o


func _list(parent: Control) -> ItemList:
	var l := ItemList.new()
	l.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	l.size_flags_vertical = Control.SIZE_EXPAND_FILL
	l.custom_minimum_size = Vector2(0, 80)
	l.item_activated.connect(func(_i: int) -> void: _go_to_key(l))
	parent.add_child(l)
	return l


func _button(text: String, tip: String, callback: Callable) -> Button:
	var b := Button.new()
	b.text = text
	b.tooltip_text = tip
	b.pressed.connect(callback)
	return b


# ---------------------------------------------------------------------------------------------------------------

func set_node(id: String) -> void:
	node_id = id
	refresh()


## Rebuilds what the panel shows from the document and the sliders. Cheap enough to call on every change.
func refresh() -> void:
	if document == null:
		return
	_building = true
	var node := document.find_node(node_id)
	var keep_a := _selected_param(_param_a)
	var keep_b := _selected_param(_param_b)
	var keep_prop := _property.get_item_text(_property.selected) if _property.selected >= 0 else ""
	_fill_params(_param_a, false, keep_a)
	_fill_params(_param_b, true, keep_b)
	_property.clear()
	if node.is_empty():
		_info.text = "Select a part in the tree."
	else:
		_info.text = "%s (%s)" % [node.get("name", node_id), node["type"]]
		for p in PuppeteerKeyShapes.properties_of(node["type"]):
			_property.add_item(p)
			if p == keep_prop:
				_property.select(_property.item_count - 1)
		if _property.selected < 0 and _property.item_count > 0:
			_property.select(0)
	_building = false
	_rebuild_values_and_keys()
	_update_handles()


func _selected_param(o: OptionButton) -> String:
	if o.selected < 0:
		return ""
	return String(o.get_item_metadata(o.selected)) if o.get_item_metadata(o.selected) != null else ""


func _fill_params(o: OptionButton, optional: bool, keep: String) -> void:
	o.clear()
	if optional:
		o.add_item("(none)")
		o.set_item_metadata(0, "")
	var chosen := -1
	for p: Dictionary in document.document.get("parameters", []):
		o.add_item(String(p.get("name", p["id"])))
		o.set_item_metadata(o.item_count - 1, String(p["id"]))
		if String(p["id"]) == keep:
			chosen = o.item_count - 1
	if chosen >= 0:
		o.select(chosen)
	elif o.item_count > 0:
		o.select(0)
	if optional and chosen < 0:
		o.select(0)


## What a change would be made for: {node, property, params, at}, or {} if something is missing.
func get_context() -> Dictionary:
	if document == null or node_id == "" or document.find_node(node_id).is_empty() or _property.selected < 0:
		return {}
	var a := _selected_param(_param_a)
	if a == "":
		return {}
	var params := [a]
	var b := _selected_param(_param_b)
	if b != "" and b != a:
		params.append(b)
	return {"node": node_id, "property": _property.get_item_text(_property.selected), "params": params, "at": values_of.call(params)}


func _rebuild_values_and_keys() -> void:
	for c in _value_box.get_children():
		c.queue_free()
	_spins.clear()
	_keys_a.clear()
	_keys_b.clear()
	var ctx := get_context()
	_mouse.visible = not ctx.is_empty() and ctx["property"] == "offsets"
	if ctx.is_empty():
		_status.text = "Pick a parameter."
		return
	var binding := document.get_binding(ctx["node"], ctx["property"], ctx["params"])
	var at: Array = ctx["at"]
	var has_key := false
	if not binding.is_empty():
		has_key = PuppeteerKeyShapes.value_index(document.document, binding, at) >= 0
		var axes: Array = [binding["keys"]] if (ctx["params"] as Array).size() == 1 else binding["keys"]
		for k in axes[0]:
			_keys_a.add_item("%s = %s" % [ctx["params"][0], String.num(float(k), 3)])
			_keys_a.set_item_metadata(_keys_a.item_count - 1, float(k))
		if axes.size() > 1:
			for k in axes[1]:
				_keys_b.add_item("%s = %s" % [ctx["params"][1], String.num(float(k), 3)])
				_keys_b.set_item_metadata(_keys_b.item_count - 1, float(k))
	_keys_b.visible = (ctx["params"] as Array).size() > 1
	if ctx["property"] != "offsets":
		_add_value_editors(ctx, binding, at)
	if has_key:
		_status.text = "The sliders are on a key: changes go into it."
	elif binding.is_empty():
		_status.text = "No key shape yet. The first change makes a key at the slider positions (and one at the default)."
	else:
		_status.text = "Between keys: the first change makes a key here."


func _add_value_editors(ctx: Dictionary, binding: Dictionary, at: Array) -> void:
	var node := document.find_node(ctx["node"])
	var value: Variant = PuppeteerKeyShapes.evaluate(binding, at) if not binding.is_empty() else PuppeteerKeyShapes.rest_value(ctx["property"], node)
	var comps: Array = value if value is Array else [value]
	var labels := ["x", "y"] if comps.size() == 2 else ["value"]
	for i in comps.size():
		var label := Label.new()
		label.text = labels[i]
		_value_box.add_child(label)
		var spin := SpinBox.new()
		spin.min_value = -100000.0
		spin.max_value = 100000.0
		spin.step = 0.01
		spin.allow_greater = true
		spin.allow_lesser = true
		spin.value = float(comps[i])
		spin.custom_minimum_size = Vector2(90, 0)
		spin.value_changed.connect(_on_value_edited.bind(i))
		_value_box.add_child(spin)
		_spins.append(spin)


func _on_value_edited(_v: float, _index: int) -> void:
	if _building:
		return
	var ctx := get_context()
	if ctx.is_empty():
		return
	var v: Variant
	if _spins.size() == 2:
		v = [_spins[0].value, _spins[1].value]
	else:
		v = _spins[0].value
	document.set_key_value(ctx["node"], ctx["property"], ctx["params"], ctx["at"], v, "value:%s:%s" % [ctx["node"], ctx["property"]])


func _on_add_key() -> void:
	var ctx := get_context()
	if ctx.is_empty():
		return
	document.add_key(ctx["node"], ctx["property"], ctx["params"], ctx["at"])


func _on_remove_key() -> void:
	var ctx := get_context()
	if ctx.is_empty():
		return
	for axis in 2:
		var list := _keys_a if axis == 0 else _keys_b
		var sel := list.get_selected_items()
		if not sel.is_empty():
			document.remove_key(ctx["node"], ctx["property"], ctx["params"], axis, float(list.get_item_metadata(sel[0])))
			return


func _on_remove_all() -> void:
	var ctx := get_context()
	if not ctx.is_empty():
		document.remove_binding(ctx["node"], ctx["property"], ctx["params"])


func _go_to_key(list: ItemList) -> void:
	var ctx := get_context()
	var sel := list.get_selected_items()
	if ctx.is_empty() or sel.is_empty():
		return
	var axis := 0 if list == _keys_a else 1
	set_slider.call(ctx["params"][axis], float(list.get_item_metadata(sel[0])))


# ---------------------------------------------------------------------------------------------------------------
# Mouse editing

func _update_handles() -> void:
	if view == null:
		return
	var node := document.find_node(node_id) if document != null else {}
	var ctx := get_context()
	if _mouse.button_pressed and _mouse.visible and not node.is_empty() and (node["type"] == "mesh" or node["type"] == "warp" or node["type"] == "curve") and not ctx.is_empty() and ctx["property"] == "offsets":
		view.handle_node = node_id
	else:
		view.handle_node = ""


## Connect to [signal PuppeteerStudioView.handles_dragged].
func on_handles_dragged(indices: PackedInt32Array, delta: Vector2, drag_id: int) -> void:
	var ctx := get_context()
	if ctx.is_empty() or ctx["property"] != "offsets":
		return
	var local := view.to_local_deltas(indices, delta)
	if local.size() != indices.size():
		return
	document.add_offsets(ctx["node"], ctx["params"], ctx["at"], indices, local, "drag:%d" % drag_id)
