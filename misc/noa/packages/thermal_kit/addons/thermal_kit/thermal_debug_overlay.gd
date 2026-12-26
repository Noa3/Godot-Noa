class_name ThermalDebugOverlay
extends CanvasLayer
## A small panel for testing: the current heat level and temperature, which source answers, the active rules, a graph of the
## last three minutes and buttons that simulate a hot device (hold a level, or heat up over one minute). F10 shows and hides it.
## Debug builds only, unless the profile allows simulation in release builds.
##
## Add it as a child of a [ThermalGovernor] (the governor does this for you when [member ThermalGovernor.show_debug_overlay]
## is on), or set [member governor].

@export var governor: ThermalGovernor
@export var toggle_key: Key = KEY_F10
@export var start_visible: bool = true

var _panel: PanelContainer
var _title: Label
var _details: Label
var _graph: Control
var _accum: float = 0.0
const LEVEL_COLORS: Array[Color] = [Color(0.45, 0.8, 0.5), Color(0.9, 0.85, 0.4), Color(0.95, 0.65, 0.3), Color(0.95, 0.4, 0.3), Color(0.85, 0.2, 0.5)]


func _ready() -> void:
	layer = 100
	process_mode = Node.PROCESS_MODE_ALWAYS
	if governor == null and get_parent() is ThermalGovernor:
		governor = get_parent()
	_build()
	_panel.visible = start_visible
	set_process(start_visible)


func _unhandled_key_input(event: InputEvent) -> void:
	var key := event as InputEventKey
	if key != null and key.pressed and not key.echo and key.keycode == toggle_key:
		_panel.visible = not _panel.visible
		set_process(_panel.visible)
		get_viewport().set_input_as_handled()


func _build() -> void:
	_panel = PanelContainer.new()
	_panel.position = Vector2(12, 12)
	add_child(_panel)
	var box := VBoxContainer.new()
	_panel.add_child(box)
	_title = Label.new()
	box.add_child(_title)
	_details = Label.new()
	_details.add_theme_font_size_override("font_size", 13)
	box.add_child(_details)
	_graph = Control.new()
	_graph.custom_minimum_size = Vector2(320, 70)
	_graph.draw.connect(_draw_graph)
	box.add_child(_graph)
	var row := HBoxContainer.new()
	box.add_child(row)
	var auto := Button.new()
	auto.text = "Real"
	auto.tooltip_text = "Stop simulating, use the real sensors"
	auto.pressed.connect(func() -> void: governor.stop_simulation())
	row.add_child(auto)
	for i in ThermalLevel.NAMES.size():
		var b := Button.new()
		b.text = str(i)
		b.tooltip_text = "Simulate: %s" % ThermalLevel.NAMES[i]
		b.pressed.connect(func() -> void: governor.simulate(i))
		row.add_child(b)
	var ramp := Button.new()
	ramp.text = "Heat up 60 s"
	ramp.tooltip_text = "Simulate a device that heats up from Normal to Critical in one minute"
	ramp.pressed.connect(func() -> void: governor.simulate_ramp(ThermalLevel.CRITICAL, 60.0))
	row.add_child(ramp)
	var cool := Button.new()
	cool.text = "Cool down 60 s"
	cool.pressed.connect(func() -> void: governor.simulate_ramp(ThermalLevel.NORMAL, 60.0))
	row.add_child(cool)


func _process(delta: float) -> void:
	if governor == null:
		return
	_accum += delta
	if _accum < 0.25:
		return
	_accum = 0.0
	var rep := governor.get_report()
	var guess := "" if rep["real_sensor"] or rep["simulating"] else "  (guess from frame times)"
	if not rep["has_heat_information"]:
		guess = "  (no heat information on this device)"
	_title.text = "Heat: %s%s%s" % [rep["level_name"], "  [SIMULATED]" if rep["simulating"] else "", guess]
	var r: Dictionary = rep["reading"]
	var lines: PackedStringArray = []
	if not r.is_empty():
		var t: float = r["temperature_c"]
		var h: float = r["headroom"]
		lines.append("source: %s   temperature: %s   headroom: %s" % [r["source"], "%.1f C" % t if not is_nan(t) else "-", "%.2f" % h if not is_nan(h) else "-"])
	for s in rep["sources"]:
		if not s["available"]:
			lines.append("%s: unavailable - %s" % [s["id"], s["note"]])
	for rule in rep["rules"]:
		lines.append("rule %s: %s" % [rule["name"], "ACTIVE" if rule["active"] else "idle"])
	for a in rep["applied"]:
		lines.append("in effect: " + a)
	for k in rep["problems"]:
		lines.append("problem: %s: %s" % [k, rep["problems"][k]])
	_details.text = "\n".join(lines)
	_graph.queue_redraw()


func _draw_graph() -> void:
	if governor == null:
		return
	var size := _graph.size
	_graph.draw_rect(Rect2(Vector2.ZERO, size), Color(0, 0, 0, 0.35))
	for lv in range(1, 5):
		var gy := size.y - (float(lv) / 4.0) * (size.y - 6.0) - 3.0
		_graph.draw_line(Vector2(0, gy), Vector2(size.x, gy), Color(1, 1, 1, 0.12), 1.0)
	var data := governor.history_levels
	if data.size() < 2:
		return
	var step := size.x / float(ThermalGovernor.HISTORY_SIZE - 1)
	var x0 := size.x - step * float(data.size() - 1)
	for i in data.size() - 1:
		var a := Vector2(x0 + step * i, size.y - (data[i] / 4.0) * (size.y - 6.0) - 3.0)
		var b := Vector2(x0 + step * (i + 1), size.y - (data[i + 1] / 4.0) * (size.y - 6.0) - 3.0)
		_graph.draw_line(a, b, LEVEL_COLORS[clampi(int(data[i + 1]), 0, 4)], 2.0)
