extends CanvasLayer
## Einfaches Nachrichtenfenster und Auswahlmenue fuer importierte Events.
## Mit `auto_accept = true` (Tests) wird nicht gewartet; `shown` merkt sich die Texte.

const State = preload("rpgm_state.gd")

var auto_accept: bool = false
var auto_choice: int = 0
var shown: Array = []

var _panel: PanelContainer
var _label: Label
var _choices_box: VBoxContainer

func _ready() -> void:
	layer = 20
	_panel = PanelContainer.new()
	_panel.anchor_left = 0.0
	_panel.anchor_right = 1.0
	_panel.anchor_top = 1.0
	_panel.anchor_bottom = 1.0
	_panel.offset_left = 12
	_panel.offset_right = -12
	_panel.offset_top = -168
	_panel.offset_bottom = -12
	_panel.visible = false
	_label = Label.new()
	_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_panel.add_child(_label)
	add_child(_panel)
	_choices_box = VBoxContainer.new()
	_choices_box.anchor_left = 1.0
	_choices_box.anchor_right = 1.0
	_choices_box.anchor_top = 1.0
	_choices_box.anchor_bottom = 1.0
	_choices_box.offset_left = -260
	_choices_box.offset_right = -12
	_choices_box.offset_top = -330
	_choices_box.offset_bottom = -180
	_choices_box.visible = false
	add_child(_choices_box)

## Ersetzt RPG-Maker-Textcodes (\V[n], \N[n], \P[n], \G, \\) und entfernt Farb-/Zeichencodes.
static func convert_text(text: String) -> String:
	var out := text
	var rx := RegEx.new()
	rx.compile("\\\\[Vv]\\[(\\d+)\\]")
	for m in rx.search_all(out):
		out = out.replace(m.get_string(), str(State.get_var(int(m.get_string(1)))))
	rx.compile("\\\\[Nn]\\[(\\d+)\\]")
	for m in rx.search_all(out):
		out = out.replace(m.get_string(), State.actor_name(int(m.get_string(1))))
	rx.compile("\\\\[Pp]\\[(\\d+)\\]")
	for m in rx.search_all(out):
		var idx := int(m.get_string(1)) - 1
		var name := State.actor_name(int(State.party[idx])) if idx >= 0 and idx < State.party.size() else ""
		out = out.replace(m.get_string(), name)
	out = out.replace("\\G", str(State.table_entry("System", -1).get("currencyUnit", "G")))
	rx.compile("\\\\[CcIi]\\[\\d+\\]")
	out = rx.sub(out, "", true)
	rx.compile("\\\\[{}.|!><^$]")
	out = rx.sub(out, "", true)
	return out.replace("\\\\", "\\")

func show_text(text: String, position: int = 2) -> void:
	var converted := convert_text(text)
	shown.append(converted)
	if auto_accept:
		return
	_label.text = converted
	_panel.visible = true
	await _wait_accept()
	_panel.visible = false

## Gibt den gewaehlten Index zurueck; bei Abbruch den Wert aus cancel_type (-2 = Zweig "Abbruch").
func show_choices(choices: Array, cancel_type: int) -> int:
	shown.append("choices:" + ",".join(PackedStringArray(choices.map(func(c: Variant) -> String: return str(c)))))
	if auto_accept:
		return clampi(auto_choice, 0, choices.size() - 1)
	var result := -99
	for child in _choices_box.get_children():
		child.queue_free()
	for i in choices.size():
		var b := Button.new()
		b.text = convert_text(str(choices[i]))
		b.pressed.connect(func() -> void: result = i)
		_choices_box.add_child(b)
	_choices_box.visible = true
	(_choices_box.get_child(0) as Button).grab_focus()
	while result == -99:
		await get_tree().process_frame
		if Input.is_action_just_pressed("ui_cancel") and cancel_type != -1:
			result = cancel_type
	_choices_box.visible = false
	return result

func _wait_accept() -> void:
	await get_tree().process_frame
	while not Input.is_action_just_pressed("ui_accept") and not Input.is_action_just_pressed("ui_cancel"):
		await get_tree().process_frame
