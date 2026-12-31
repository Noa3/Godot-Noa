@tool
class_name PuppeteerChainsPanel
extends PuppeteerTimedPanel
## The "Chains" tab: rows of rods that hang from a root and swing (long hair, a skirt, a tail, a ribbon). A chain follows some sliders
## (head turn and body sway shift its root sideways, head angle tilts it), and it either bends one drawn strand (a curve of the figure)
## or writes the swing of a rod into a slider that key shapes use. "Try" swings the first input slider and shows what the chain does.

const _STIFFNESS := ["soft", "low", "mid", "high"]
const _KIND_TEXT := ["Shifts it sideways (head turn, body sway)", "Tilts it (head angle)"]

var _list_chains: ItemList
var _status: Label
# Add a chain
var _new_input: OptionButton
var _new_kind: OptionButton
var _new_weight: SpinBox
var _new_segments: SpinBox
var _new_length: SpinBox
var _new_curve: OptionButton
var _new_output: OptionButton
# The selected chain
var _stiffness: OptionButton
var _length: SpinBox
var _drag: SpinBox
var _wind: SpinBox
var _intensity: SpinBox
var _reach: SpinBox
var _tilt: SpinBox
var _scale: SpinBox
var _summary: Label
var _inputs: ItemList
var _weight: SpinBox
var _kind: OptionButton
var _tween: Tween


func _init() -> void:
	name = "Chains"
	_status = Label.new()
	_status.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_status.text = "A chain makes hair, a skirt or a tail swing."
	add_child(_status)
	_list_chains = _list(90)
	_list_chains.item_selected.connect(func(_i: int) -> void: _show_selected())
	_summary = Label.new()
	_summary.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	add_child(_summary)
	var row := HBoxContainer.new()
	row.add_child(_button("Remove", "Remove the selected chain", _on_remove))
	row.add_child(_button("Try", "Swing the first input slider of the selected chain to one side and back", _on_try))
	add_child(row)

	_stiffness = OptionButton.new()
	for s: String in _STIFFNESS:
		_stiffness.add_item(s.capitalize())
	_row("Stiffness", _stiffness, "How fast the whole chain swings: soft is slow and floppy, high is quick and stiff.")
	_stiffness.item_selected.connect(_on_stiffness)
	_length = _spin(1.0, 5000.0, 1.0)
	_row("Length", _length, "How long the chain is, in figure units (the size of the picture).")
	_drag = _spin(0.0, 1.0, 0.01)
	_row("Drag", _drag, "Air resistance: 0 swings long, 1 stops at once.")
	_wind = _spin(0.0, 1.0, 0.01)
	_row("Wind", _wind, "How much the figure's wind moves it.")
	_intensity = _spin(0.0, 2.0, 0.01)
	_row("Intensity", _intensity, "How strong the swing is shown (1 = as calculated).")
	_reach = _spin(-2000.0, 2000.0, 1.0)
	_row("Reach", _reach, "How far a full head turn or body sway shifts the root sideways, in figure units.")
	_tilt = _spin(-180.0, 180.0, 0.5, "°")
	_row("Tilt", _tilt, "How far a full head angle tilts the root. Positive is clockwise on the screen.")
	_scale = _spin(-20.0, 20.0, 0.05)
	_row("Output scale", _scale, "For chains that write a slider: how far the slider moves for a full swing. A chain that bends a strand has none.")
	for s: SpinBox in [_length, _drag, _wind, _intensity, _reach, _tilt, _scale]:
		s.value_changed.connect(_on_value_changed.bind(s))

	_inputs = _list(60, null, true)
	_inputs.item_selected.connect(func(_i: int) -> void: _show_input())
	_weight = _spin(-5.0, 5.0, 0.05)
	_row("Input weight", _weight, "How strongly the selected input counts (negative swings the other way).")
	_weight.value_changed.connect(_on_weight)
	_kind = OptionButton.new()
	for t: String in _KIND_TEXT:
		_kind.add_item(t)
	_row("Input does", _kind, "What the selected input does to the root of the chain.")
	_kind.item_selected.connect(_on_kind)
	var in_row := HBoxContainer.new()
	in_row.add_child(_button("Add input", "Make the selected chain follow the slider chosen under \"Follows\" below as well", _on_add_input))
	in_row.add_child(_button("Remove input", "Stop following the selected input (a chain needs at least one)", _on_remove_input))
	add_child(in_row)

	var head := Label.new()
	head.text = "New chain"
	head.add_theme_font_size_override("font_size", 15)
	add_child(head)
	_new_input = OptionButton.new()
	_row("Follows", _new_input, "A slider the chain follows, for example head turn.")
	_new_kind = OptionButton.new()
	for t: String in _KIND_TEXT:
		_new_kind.add_item(t)
	_row("It", _new_kind, "What this slider does to the root of the chain.")
	_new_weight = _spin(-5.0, 5.0, 0.05)
	_new_weight.value = 1.0
	_row("Weight", _new_weight, "How strongly this input counts.")
	_new_segments = _spin(1.0, 8.0, 1.0)
	_new_segments.value = 4.0
	_row("Rods", _new_segments, "More rods bend smoother and cost a little more.")
	_new_length = _spin(1.0, 5000.0, 1.0)
	_new_length.value = 300.0
	_row("Length", _new_length, "How long the chain is, in figure units.")
	_new_curve = OptionButton.new()
	_row("Bends", _new_curve, "A curve of the figure (see Rig > Start) that the chain bends as a whole: a lock of hair, a skirt.")
	_new_output = OptionButton.new()
	_row("Writes to", _new_output, "A slider that gets the swing of the tip, for key shapes to use. Needed when no curve is chosen.")
	add_child(_button("Add chain", "Make a chain from the settings above", _on_add))


func refresh() -> void:
	if document == null:
		return
	_building = true
	var keep := _selected_meta(_list_chains)
	_list_chains.clear()
	for c: Dictionary in document.document.get("chains", []):
		_list_chains.add_item(_title(c))
		_list_chains.set_item_metadata(_list_chains.item_count - 1, String(c["id"]))
	_select_by_meta(_list_chains, keep)
	if _list_chains.get_selected_items().is_empty() and _list_chains.item_count > 0:
		_list_chains.select(0)
	_param_options(_new_input, _option_id(_new_input))
	var keep_out := _option_id(_new_output)
	_new_output.clear()
	_new_output.add_item("(none)")
	_new_output.set_item_metadata(0, "")
	for p: Dictionary in document.document.get("parameters", []):
		_new_output.add_item(String(p.get("name", p["id"])))
		_new_output.set_item_metadata(_new_output.item_count - 1, String(p["id"]))
		if String(p["id"]) == keep_out:
			_new_output.select(_new_output.item_count - 1)
	if _new_output.selected < 0:
		_new_output.select(0)
	var keep_curve := _option_id(_new_curve)
	_new_curve.clear()
	_new_curve.add_item("(none)")
	_new_curve.set_item_metadata(0, "")
	for n: Dictionary in document.document.get("nodes", []):
		if String(n.get("type", "")) == "curve":
			_new_curve.add_item(String(n.get("name", n["id"])))
			_new_curve.set_item_metadata(_new_curve.item_count - 1, String(n["id"]))
			if String(n["id"]) == keep_curve:
				_new_curve.select(_new_curve.item_count - 1)
	_building = false
	_show_selected()


func _title(c: Dictionary) -> String:
	var what := "bends %s" % c["bend"] if c.has("bend") else "writes %s" % ", ".join((c["outputs"] as Array).map(func(o: Dictionary) -> String: return String(o["param"])))
	return "%s  (%d rods, %s)" % [c["id"], int(c["segments"]), what]


func _chain() -> Dictionary:
	var id := _selected_meta(_list_chains)
	for c: Dictionary in document.document.get("chains", []) if document != null else []:
		if String(c["id"]) == id:
			return c
	return {}


func _show_selected() -> void:
	_building = true
	var c := _chain()
	var has := not c.is_empty()
	for s: SpinBox in [_length, _drag, _wind, _intensity, _reach, _tilt, _scale, _weight]:
		s.editable = has
	_stiffness.disabled = not has
	_kind.disabled = not has
	var keep := _selected_meta(_inputs)
	_inputs.clear()
	_summary.text = ""
	if has:
		var length := float(c["length"])
		_length.value = length
		_drag.value = float(c.get("drag", 0.4))
		_wind.value = float(c.get("wind", 0.0))
		_intensity.value = float(c.get("intensity", 1.0))
		_reach.value = float(c.get("reach", length * 0.15))
		_tilt.value = float(c.get("tilt", 20.0))
		var outs: Array = c["outputs"]
		_scale.value = float(outs[0]["scale"]) if not outs.is_empty() else 0.0
		_scale.editable = not outs.is_empty()
		if c.has("frequency"):
			_stiffness.select(-1)
			_summary.text = "Swings at %s Hz (set in the file). Pick a stiffness to replace it." % String.num(float(c["frequency"]), 2)
		else:
			_stiffness.select(maxi(0, _STIFFNESS.find(String(c.get("stiffness", "mid")))))
		for i: Dictionary in c["inputs"]:
			_inputs.add_item("%s   (%s, weight %s)" % [i["param"], "sideways" if String(i.get("kind", "x")) == "x" else "tilt", String.num(float(i["weight"]), 2)])
			_inputs.set_item_metadata(_inputs.item_count - 1, String(i["param"]))
		if _inputs.item_count > 0:
			_select_by_meta(_inputs, keep)
			if _inputs.get_selected_items().is_empty():
				_inputs.select(0)
	_building = false
	_show_input()


func _show_input() -> void:
	var c := _chain()
	_building = true
	_weight.value = 0.0
	for i: Dictionary in c.get("inputs", []):
		if String(i["param"]) == _selected_meta(_inputs):
			_weight.value = float(i["weight"])
			_kind.select(0 if String(i.get("kind", "x")) == "x" else 1)
	_building = false


func _kind_of(o: OptionButton) -> String:
	return "x" if o.selected <= 0 else "angle"


func _on_add() -> void:
	if document == null:
		return
	var curve := _option_id(_new_curve)
	var out := _option_id(_new_output)
	var inp := _option_id(_new_input)
	if inp == "":
		_status.text = "Pick the slider the chain follows."
		return
	if curve == "" and out == "":
		_status.text = "Not added: choose a curve to bend or a slider to write to."
		return
	var base := "chain_" + (curve if curve != "" else out)
	var id := PuppeteerAnimEdits.unique_id(document.document.get("chains", []), base)
	var outputs := [] if out == "" else [{"segment": "tip", "param": out, "scale": 1.0}]
	var config := {"segments": int(_new_segments.value), "length": _new_length.value}
	if curve != "":
		config["bend"] = curve
	if document.add_chain(id, [{"param": inp, "weight": _new_weight.value, "kind": _kind_of(_new_kind)}], outputs, config):
		_status.text = "Added %s. Try it, then set the stiffness and reach so the swing looks right." % id
		_select_by_meta(_list_chains, id)
		_show_selected()
	else:
		_status.text = "Not added: the slider to write to must differ from the one followed and cannot belong to a spring or another chain, and the number of rods must be 1 to 8."


func _on_remove() -> void:
	var id := _selected_meta(_list_chains)
	if document != null and id != "":
		document.remove_chain(id)


func _on_stiffness(index: int) -> void:
	if _building or document == null or _chain().is_empty():
		return
	document.set_chain_stiffness(_selected_meta(_list_chains), _STIFFNESS[index])


func _on_value_changed(v: float, spin: SpinBox) -> void:
	if _building or document == null or _chain().is_empty():
		return
	var field := "length" if spin == _length else "drag" if spin == _drag else "wind" if spin == _wind else "intensity" if spin == _intensity \
			else "reach" if spin == _reach else "tilt" if spin == _tilt else "scale"
	document.set_chain_value(_selected_meta(_list_chains), field, v, "chain_" + field)


func _on_weight(v: float) -> void:
	if _building or document == null or _chain().is_empty():
		return
	document.set_chain_input(_selected_meta(_list_chains), _selected_meta(_inputs), v, "", "chain_weight")


func _on_kind(index: int) -> void:
	if _building or document == null or _chain().is_empty():
		return
	document.set_chain_input(_selected_meta(_list_chains), _selected_meta(_inputs), _weight.value, "x" if index == 0 else "angle")


func _on_add_input() -> void:
	var c := _chain()
	if c.is_empty():
		return
	var inp := _option_id(_new_input)
	if document.add_chain_input(String(c["id"]), inp, _new_weight.value, _kind_of(_new_kind)):
		_status.text = "%s now follows %s." % [c["id"], inp]
	else:
		_status.text = "Not added: it already follows that slider, or the slider belongs to a spring or a chain."


func _on_remove_input() -> void:
	var c := _chain()
	if c.is_empty() or _selected_meta(_inputs) == "":
		return
	if not document.remove_chain_input(String(c["id"]), _selected_meta(_inputs)):
		_status.text = "A chain needs at least one input."


func _on_try() -> void:
	var c := _chain()
	if c.is_empty() or set_slider.is_null():
		return
	var first: Dictionary = c["inputs"][0]
	var inp := String(first["param"])
	var def := document.find_parameter(inp)
	var lo := float(def["min"])
	var hi := float(def["max"])
	var mid := (lo + hi) * 0.5
	var side := lerpf(mid, hi if float(first["weight"]) >= 0.0 else lo, 0.8)
	if _tween != null and _tween.is_valid():
		_tween.kill()
	_tween = create_tween()
	_tween.tween_method(func(v: float) -> void: set_slider.call(inp, v), float(values_of.call([inp])[0]), side, 0.25)
	_tween.tween_interval(0.15)
	_tween.tween_method(func(v: float) -> void: set_slider.call(inp, v), side, mid, 0.15)
	_tween.tween_interval(1.5)
