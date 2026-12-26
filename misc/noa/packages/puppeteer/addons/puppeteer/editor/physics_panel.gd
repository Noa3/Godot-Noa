@tool
class_name PuppeteerPhysicsPanel
extends PuppeteerTimedPanel
## The "Physics" tab: springs that make a slider follow other sliders with delay and overshoot (hair, leaves, tails). Pick an
## output slider and the sliders it follows, set frequency (how fast it swings) and damping (1 = no overshoot, lower = swings
## longer), and use "Try" to swing the first input slider and watch the figure.

var _list_springs: ItemList
var _output: OptionButton
var _input: OptionButton
var _input_weight: SpinBox
var _freq: SpinBox
var _damping: SpinBox
var _kick: SpinBox
var _scale: SpinBox
var _inputs: ItemList
var _weight: SpinBox
var _status: Label
var _tween: Tween


func _init() -> void:
	name = "Physics"
	_status = Label.new()
	_status.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_status.text = "A spring makes a slider follow other sliders with delay."
	add_child(_status)
	_list_springs = _list(90)
	_list_springs.item_selected.connect(func(_i: int) -> void: _show_selected())
	_output = OptionButton.new()
	_row("Output slider", _output, "The slider the spring moves (for example the hair sway slider). It must have key shapes to show.")
	_input = OptionButton.new()
	_row("Follows", _input, "A slider the spring follows (for example head angle). More can be added after.")
	_input_weight = _spin(-5.0, 5.0, 0.05)
	_input_weight.value = 1.0
	_row("Weight", _input_weight, "How strongly this input counts.")
	var add_row := HBoxContainer.new()
	add_row.add_child(_button("Add spring", "Make a spring from the output and the first input", _on_add))
	add_row.add_child(_button("Remove", "Remove the selected spring", _on_remove))
	add_row.add_child(_button("Try", "Swing the first input slider of the selected spring to one side and back", _on_try))
	add_child(add_row)
	_freq = _spin(0.1, 30.0, 0.05, " Hz")
	_row("Frequency", _freq, "How fast it swings.")
	_damping = _spin(0.0, 2.0, 0.01)
	_row("Damping", _damping, "1 = no overshoot, below 1 it swings and settles, 0 swings forever.")
	_kick = _spin(0.0, 5.0, 0.05)
	_row("Kick", _kick, "Extra push when the input moves fast.")
	_scale = _spin(-20.0, 20.0, 0.05)
	_row("Output scale", _scale, "How far the output slider moves for a full swing of the inputs.")
	for s: SpinBox in [_freq, _damping, _kick, _scale]:
		s.value_changed.connect(_on_value_changed.bind(s))
	_inputs = _list(60)
	_inputs.item_selected.connect(func(_i: int) -> void: _show_input())
	_weight = _spin(-5.0, 5.0, 0.05)
	_row("Input weight", _weight, "The weight of the selected input above.")
	_weight.value_changed.connect(func(v: float) -> void:
		if _building or document == null:
			return
		document.set_spring_input_weight(_selected_meta(_list_springs), _selected_meta(_inputs), v, "spring_weight"))
	var in_row := HBoxContainer.new()
	in_row.add_child(_button("Add input", "Make the selected spring follow the slider chosen under \"Follows\" too", _on_add_input))
	in_row.add_child(_button("Remove input", "Stop following the selected input (a spring needs at least one)", _on_remove_input))
	add_child(in_row)


func refresh() -> void:
	if document == null:
		return
	_building = true
	var keep := _selected_meta(_list_springs)
	_list_springs.clear()
	for p: Dictionary in document.document.get("physics", []):
		_list_springs.add_item("%s  ->  %s" % [p["id"], p["output"]["param"]])
		_list_springs.set_item_metadata(_list_springs.item_count - 1, String(p["id"]))
	_select_by_meta(_list_springs, keep)
	_param_options(_output, _option_id(_output))
	_param_options(_input, _option_id(_input))
	_building = false
	_show_selected()


func _spring() -> Dictionary:
	var id := _selected_meta(_list_springs)
	for p: Dictionary in document.document.get("physics", []) if document != null else []:
		if String(p["id"]) == id:
			return p
	return {}


func _show_selected() -> void:
	_building = true
	var p := _spring()
	var has := not p.is_empty()
	for s: SpinBox in [_freq, _damping, _kick, _scale, _weight]:
		s.editable = has
	_inputs.clear()
	if has:
		_freq.value = float(p["frequency"])
		_damping.value = float(p["damping_ratio"])
		_kick.value = float(p.get("kick", 0.0))
		_scale.value = float(p["output"]["scale"])
		var keep := _selected_meta(_inputs)
		for i: Dictionary in p["inputs"]:
			_inputs.add_item("%s   (weight %s)" % [i["param"], String.num(float(i["weight"]), 2)])
			_inputs.set_item_metadata(_inputs.item_count - 1, String(i["param"]))
		if _inputs.item_count > 0:
			_select_by_meta(_inputs, keep)
			if _inputs.get_selected_items().is_empty():
				_inputs.select(0)
	_building = false
	_show_input()


func _show_input() -> void:
	var p := _spring()
	_building = true
	_weight.value = 0.0
	for i: Dictionary in p.get("inputs", []):
		if String(i["param"]) == _selected_meta(_inputs):
			_weight.value = float(i["weight"])
	_building = false


func _on_add() -> void:
	if document == null:
		return
	var out := _option_id(_output)
	var inp := _option_id(_input)
	var list: Array = document.document.get("physics", [])
	var id := PuppeteerAnimEdits.unique_id(list, "spring_" + out)
	if document.add_spring(id, [{"param": inp, "weight": _input_weight.value}], out, 1.0):
		_status.text = "Added %s. Try it, then set the output scale so the swing looks right." % id
		_select_by_meta(_list_springs, id)
	else:
		_status.text = "Not added: an output slider can have one spring, an input cannot be an output of another spring, and input and output must differ."


func _on_remove() -> void:
	var id := _selected_meta(_list_springs)
	if document != null and id != "":
		document.remove_spring(id)


func _on_add_input() -> void:
	var p := _spring()
	if p.is_empty():
		return
	var id := _selected_meta(_list_springs)
	var inp := _option_id(_input)
	for i: Dictionary in p["inputs"]:
		if String(i["param"]) == inp:
			_status.text = "It already follows that slider."
			return
	var inputs: Array = (p["inputs"] as Array).duplicate(true)
	inputs.append({"param": inp, "weight": _input_weight.value})
	_replace_inputs(id, inputs)


func _on_remove_input() -> void:
	var p := _spring()
	var inp := _selected_meta(_inputs)
	if p.is_empty() or (p["inputs"] as Array).size() < 2 or inp == "":
		_status.text = "A spring needs at least one input."
		return
	var inputs := []
	for i: Dictionary in p["inputs"]:
		if String(i["param"]) != inp:
			inputs.append(i.duplicate())
	_replace_inputs(_selected_meta(_list_springs), inputs)


## Replaces a spring's inputs in one undo step (remove and add again keeps everything else).
func _replace_inputs(id: String, inputs: Array) -> void:
	var p := _spring()
	if p.is_empty():
		return
	var next: Dictionary = document.document.duplicate(true)
	for q: Dictionary in next["physics"]:
		if String(q["id"]) == id:
			q["inputs"] = inputs
	document.set_state("Change spring input", next, document.images)


func _on_value_changed(v: float, spin: SpinBox) -> void:
	if _building or document == null:
		return
	var id := _selected_meta(_list_springs)
	var field := "frequency" if spin == _freq else "damping_ratio" if spin == _damping else "kick" if spin == _kick else "scale"
	document.set_spring_value(id, field, v, "spring_" + field)


func _on_try() -> void:
	var p := _spring()
	if p.is_empty() or set_slider.is_null():
		return
	var inp := String(p["inputs"][0]["param"])
	var def := document.find_parameter(inp)
	var lo := float(def["min"])
	var hi := float(def["max"])
	var mid := (lo + hi) * 0.5
	var side := lerpf(mid, hi if float(p["inputs"][0]["weight"]) >= 0.0 else lo, 0.8)
	if _tween != null and _tween.is_valid():
		_tween.kill()
	_tween = create_tween()
	_tween.tween_method(func(v: float) -> void: set_slider.call(inp, v), float(values_of.call([inp])[0]), side, 0.25)
	_tween.tween_interval(0.15)
	_tween.tween_method(func(v: float) -> void: set_slider.call(inp, v), side, mid, 0.15)
	_tween.tween_interval(1.5)
