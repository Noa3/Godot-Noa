@tool
class_name PuppeteerMotionPanel
extends PuppeteerTimedPanel
## The "Motions" tab: an animation of sliders over time (idle sway, a nod, looking around). Pose the sliders, move the playhead,
## press "Key sliders here" to put keys on the playhead; drag the playhead to see the figure at that time; "Play" runs the motion
## on the figure through Godot's AnimationPlayer, exactly like a game would play it. "Save as Animation..." writes it as a Godot
## Animation resource for your own AnimationPlayer.

var _list_motions: ItemList
var _name_edit: LineEdit
var _length: SpinBox
var _loop: CheckBox
var _fade_in: SpinBox
var _fade_out: SpinBox
var _timeline: PuppeteerTimelineView
var _time_label: Label
var _curves: ItemList
var _interp: OptionButton
var _keys: ItemList
var _status: Label
var _play: Button
var _player: AnimationPlayer
var _save_dialog: FileDialog
var _playing := false
var _speed: OptionButton
var _repeat: CheckBox
## The marked section of the preview in seconds (from, to); (-1, -1) = none. Not saved: it is for judging a blink or an early stop.
var _section := Vector2(-1.0, -1.0)
var _section_motion := ""
const SPEEDS := [1.0, 0.5, 0.25]
const MIN_SECTION := 0.05


## The timeline with its playhead and the "Key sliders here" button. The Studio puts it below the figure over the full width; a panel
## used alone keeps it at its end.
var timeline_box: VBoxContainer
## False hides the timeline (the Studio shows it only while the Motions page is open).
var timeline_active := true:
	set(v):
		timeline_active = v
		_update_timeline_visible()
## True shows the raw slider ids beside their names (the Studio's Advanced switch).
var show_ids := false
var _details: VBoxContainer


func _init() -> void:
	name = "Motions"
	_status = Label.new()
	_status.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_status.text = "A motion changes sliders over time."
	add_child(_status)
	_list_motions = _list(24, null, true)
	_list_motions.item_selected.connect(func(_i: int) -> void: _show_selected())
	var row := HBoxContainer.new()
	_play = _button("Play", "Play the selected motion on the figure with an AnimationPlayer; press again to stop", _on_play)
	_play.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	row.add_child(_play)
	row.add_child(_button("Remove", "Remove the selected motion", _on_remove))
	add_child(row)
	_name_edit = LineEdit.new()
	_name_edit.placeholder_text = "New motion"
	_name_edit.tooltip_text = "Type a name for a new motion (for example wave), then press Add"
	_name_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	var new_row := HBoxContainer.new()
	new_row.add_child(_name_edit)
	new_row.add_child(_button("Add", "Make an empty motion with this name", _on_add))
	add_child(new_row)
	# everything below is only shown when a motion is selected
	_details = VBoxContainer.new()
	_details.visible = false
	add_child(_details)
	_length = _spin(0.1, 600.0, 0.05, " s")
	_detail_row("Length", _length, "Seconds. Cannot be shorter than the last key.")
	_loop = CheckBox.new()
	_loop.text = "Loop"
	_details.add_child(_loop)
	_fade_in = _spin(0.0, 600.0, 0.05, " s")
	_detail_row("Fade in", _fade_in, "Seconds to blend in over the slider values")
	_fade_out = _spin(0.0, 600.0, 0.05, " s")
	_detail_row("Fade out", _fade_out, "Seconds to blend out at the end")
	for s: SpinBox in [_length, _fade_in, _fade_out]:
		s.value_changed.connect(_on_value_changed.bind(s))
	_loop.toggled.connect(func(on: bool) -> void:
		if not _building and document != null:
			document.set_motion_value(_selected_meta(_list_motions), "loop", 1.0 if on else 0.0))
	_details.add_child(_button("Save as Animation...", "Write the motion as a Godot Animation (.tres) for your own AnimationPlayer", _on_save_animation))
	timeline_box = VBoxContainer.new()
	timeline_box.visible = false
	add_child(timeline_box) # alone, the timeline is at the end of the panel; the Studio moves it below the figure
	_timeline = PuppeteerTimelineView.new()
	_timeline.time_changed.connect(_on_time_changed)
	timeline_box.add_child(_timeline)
	var trow := HBoxContainer.new()
	_time_label = Label.new()
	_time_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	trow.add_child(_time_label)
	trow.add_child(_button("Key sliders here", "Put a key at the playhead for every slider that is not at its default or already has a curve", _on_key_here))
	timeline_box.add_child(trow)
	var prow := HBoxContainer.new()
	_speed = OptionButton.new()
	for sp: float in SPEEDS:
		_speed.add_item("Speed %s" % ("full" if sp == 1.0 else ("1/2" if sp == 0.5 else "1/4")))
	_speed.tooltip_text = "How fast Play runs. Slow it down to judge a blink or a stop; the motion itself keeps its timing."
	_speed.item_selected.connect(func(_i: int) -> void: _apply_speed())
	prow.add_child(_speed)
	prow.add_child(_button("Section from here", "Start of a section to repeat: the playhead", func() -> void: _mark_section(true)))
	prow.add_child(_button("to here", "End of the section: the playhead", func() -> void: _mark_section(false)))
	_repeat = CheckBox.new()
	_repeat.text = "Repeat"
	_repeat.tooltip_text = "Play the marked section again and again. Without a section: the whole motion."
	prow.add_child(_repeat)
	prow.add_child(_button("Clear", "Take the section mark away", func() -> void: _set_section(Vector2(-1.0, -1.0))))
	timeline_box.add_child(prow)
	_details.add_child(_wrapped_label("The curves of the motion (the timeline is below the figure):"))
	_curves = _list(24, _details, true)
	_curves.item_selected.connect(func(_i: int) -> void: _show_curve())
	_interp = OptionButton.new()
	for i in PuppeteerAnimEdits.INTERPS:
		_interp.add_item(i)
	_interp.item_selected.connect(func(i: int) -> void:
		if not _building and document != null:
			document.set_curve_interp(_selected_meta(_list_motions), _selected_meta(_curves), _interp.get_item_text(i)))
	_detail_row("Curve", _interp, "linear or smooth between keys")
	_keys = _list(24, _details, true)
	var crow := HBoxContainer.new()
	crow.add_child(_button("Remove key", "Remove the selected key of the selected curve", _on_remove_key))
	crow.add_child(_button("Remove curve", "Remove the selected curve", _on_remove_curve))
	_details.add_child(crow)


## A small round picture in [param colour]: the dot in front of a curve in the list, the colour of its line in the timeline.
func _dot(colour: Color) -> Texture2D:
	var img := Image.create(14, 14, false, Image.FORMAT_RGBA8)
	for y in 14:
		for x in 14:
			if Vector2(x + 0.5, y + 0.5).distance_to(Vector2(7, 7)) <= 6.0:
				img.set_pixel(x, y, colour)
	return ImageTexture.create_from_image(img)


func _update_timeline_visible() -> void:
	if timeline_box != null:
		timeline_box.visible = timeline_active and not _motion().is_empty()


func _wrapped_label(text: String) -> Label:
	var l := Label.new()
	l.text = text
	l.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	return l


func _detail_row(label_text: String, control: Control, tip := "") -> void:
	var row := _row(label_text, control, tip)
	remove_child(row)
	_details.add_child(row)


## The preview player is made when it is needed: the editor takes a panel out of the tree and puts it back (at start-up, when
## the main screen changes), so nothing may be kept alive or freed in _enter_tree/_exit_tree.
func _ensure_player() -> AnimationPlayer:
	if _player == null or not is_instance_valid(_player):
		_player = AnimationPlayer.new()
		_player.name = "MotionPreview"
		_player.animation_finished.connect(func(_n: StringName) -> void:
			if _playing and _repeat != null and _repeat.button_pressed:
				_player.play("preview")
				_apply_speed()
				_player.seek(_section.x if _section.y > _section.x else 0.0, true)
			else:
				_set_playing(false))
	return _player


func _exit_tree() -> void:
	_stop_preview()


func refresh() -> void:
	if document == null:
		return
	_building = true
	var keep := _selected_meta(_list_motions)
	_list_motions.clear()
	for m: Dictionary in document.document.get("motions", []):
		_list_motions.add_item("%s   (%s s%s)" % [m["id"], String.num(float(m.get("duration", 0.0)), 2), ", loop" if m.get("loop", false) else ""])
		_list_motions.set_item_metadata(_list_motions.item_count - 1, String(m["id"]))
	_select_by_meta(_list_motions, keep)
	_building = false
	_show_selected()


func _motion() -> Dictionary:
	var id := _selected_meta(_list_motions)
	for m: Dictionary in document.document.get("motions", []) if document != null else []:
		if String(m["id"]) == id:
			return m
	return {}


func _ranges() -> Dictionary:
	var out := {}
	for p: Dictionary in document.document.get("parameters", []):
		out[String(p["id"])] = Vector2(float(p["min"]), float(p["max"]))
	return out


func _show_selected() -> void:
	_building = true
	var m := _motion()
	if String(m.get("id", "")) != _section_motion:
		_section_motion = String(m.get("id", ""))
		_set_section(Vector2(-1.0, -1.0))
	var has := not m.is_empty()
	_details.visible = has
	_update_timeline_visible()
	_play.disabled = not has
	for s: SpinBox in [_length, _fade_in, _fade_out]:
		s.editable = has
	_loop.disabled = not has
	if has:
		_length.value = float(m["duration"])
		_fade_in.value = float(m.get("fade_in", 0.2))
		_fade_out.value = float(m.get("fade_out", 0.2))
		_loop.button_pressed = bool(m.get("loop", false))
		_timeline.set_motion(m, _ranges())
	else:
		_timeline.set_motion({}, {})
	var keep := _selected_meta(_curves)
	_curves.clear()
	for c: Dictionary in m.get("curves", []):
		var pid := String(c["param"])
		var def := document.find_parameter(pid)
		var label := String(def.get("name", pid))
		if show_ids and label != pid:
			label += "  (%s)" % pid
		_curves.add_item("%s   (%d keys)" % [label, (c["keys"] as Array).size()], _dot(PuppeteerTimelineView.color_of(pid)))
		_curves.set_item_metadata(_curves.item_count - 1, pid)
	_select_by_meta(_curves, keep)
	_building = false
	_show_curve()
	_update_time_label()


func _show_curve() -> void:
	_building = true
	_keys.clear()
	var pid := _selected_meta(_curves)
	_timeline.selected_param = pid
	for c: Dictionary in _motion().get("curves", []):
		if String(c["param"]) == pid:
			_interp.select(PuppeteerAnimEdits.INTERPS.find(String(c.get("interp", "linear"))))
			for k: Array in c["keys"]:
				_keys.add_item("t %s   value %s" % [String.num(float(k[0]), 2), String.num(float(k[1]), 3)])
	_building = false


func _update_time_label() -> void:
	_time_label.text = "Playhead: %s s of %s s" % [String.num(_timeline.time, 2), String.num(float(_motion().get("duration", 0.0)), 2)]


func _on_add() -> void:
	if document == null:
		return
	var id := _name_edit.text.strip_edges().replace(" ", "_")
	if id.is_empty():
		_status.text = "Type a name first."
	elif document.add_motion(id, 2.0, false):
		_status.text = "Added %s. Pose the sliders, set the playhead and press \"Key sliders here\"." % id
		_name_edit.text = ""
		_select_by_meta(_list_motions, id)
		_show_selected()
	else:
		_status.text = "A motion called %s exists already." % id


func _on_remove() -> void:
	var id := _selected_meta(_list_motions)
	if document != null and id != "":
		_stop_preview()
		document.remove_motion(id)


func _on_value_changed(v: float, spin: SpinBox) -> void:
	if _building or document == null:
		return
	var field := "duration" if spin == _length else "fade_in" if spin == _fade_in else "fade_out"
	document.set_motion_value(_selected_meta(_list_motions), field, v, "motion_" + field)


func _on_time_changed(t: float) -> void:
	_stop_preview()
	_update_time_label()
	# the figure shows the motion at this time: the sliders of every curve move
	var m := _motion()
	for c: Dictionary in m.get("curves", []):
		var v := PuppeteerAnimEdits.sample(m, String(c["param"]), t)
		if v != -INF and set_slider.is_valid():
			set_slider.call(String(c["param"]), v)


func _on_key_here() -> void:
	var id := _selected_meta(_list_motions)
	if document == null or id.is_empty():
		_status.text = "Select or add a motion first."
		return
	_stop_preview()
	if document.capture_motion_keys(id, _timeline.time, _all_slider_values()):
		_status.text = "Keys set at %s s." % String.num(_timeline.time, 2)
	else:
		_status.text = "No change: no slider is away from its default and no curve changes here."


func _on_remove_key() -> void:
	var sel := _keys.get_selected_items()
	if document != null and not sel.is_empty():
		document.remove_motion_key(_selected_meta(_list_motions), _selected_meta(_curves), sel[0])


func _on_remove_curve() -> void:
	if document != null and _selected_meta(_curves) != "":
		document.remove_motion_curve(_selected_meta(_list_motions), _selected_meta(_curves))


# ---------------------------------------------------------------------------------------------------------------
# Preview with the AnimationPlayer

func _on_play() -> void:
	if _playing:
		_stop_preview()
		return
	var id := _selected_meta(_list_motions)
	if document == null or view == null or id.is_empty():
		return
	_ensure_player()
	if _player.get_parent() != view:
		if _player.get_parent() != null:
			_player.get_parent().remove_child(_player)
		view.add_child(_player)
	_player.root_node = NodePath("..")
	var anim := document.motion_animation(id, NodePath(String(view.figure.name)))
	if anim == null or anim.get_track_count() == 0:
		_status.text = "The motion has no curves yet."
		return
	var lib := AnimationLibrary.new()
	lib.add_animation("preview", anim)
	if _player.has_animation_library(""):
		_player.remove_animation_library("")
	_player.add_animation_library("", lib)
	_player.play("preview")
	_apply_speed()
	var from := _timeline.time
	if _repeat.button_pressed and _section.y > _section.x and (from < _section.x or from >= _section.y):
		from = _section.x
	_player.seek(from, true)
	_set_playing(true)


## The speed of the preview (1, 1/2 or 1/4).
func _apply_speed() -> void:
	if _player != null and is_instance_valid(_player):
		_player.speed_scale = SPEEDS[maxi(_speed.selected, 0)]


## Marks the start or the end of the section at the playhead. The end stays a little after the start (an end on the start would be no section).
func _mark_section(start: bool) -> void:
	var t := _timeline.time
	var dur := float(_motion().get("duration", 0.0))
	var s := _section
	if s.y <= s.x:
		s = Vector2(0.0, dur)
	if start:
		s.x = t
		s.y = maxf(s.y, minf(t + MIN_SECTION, dur))
		if s.y <= s.x:
			s.x = maxf(0.0, dur - MIN_SECTION)
			s.y = dur
	else:
		s.y = maxf(t, minf(s.x + MIN_SECTION, dur))
		if s.y <= s.x:
			s.x = maxf(0.0, dur - MIN_SECTION)
			s.y = dur
	_set_section(s)


func _set_section(s: Vector2) -> void:
	_section = s
	_timeline.section = s


func _set_playing(on: bool) -> void:
	_playing = on
	_play.text = "Stop" if on else "Play"
	set_process(on)


## Stops a running preview (the Studio does it when another tab is opened or another figure is loaded).
func stop_preview() -> void:
	_stop_preview()


func _stop_preview() -> void:
	if _playing and _player != null and is_instance_valid(_player):
		_player.stop()
	_set_playing(false)


func _process(_delta: float) -> void:
	if not _playing:
		return
	if _repeat.button_pressed:
		var from := _section.x if _section.y > _section.x else 0.0
		var to := _section.y if _section.y > _section.x else float(_motion().get("duration", 0.0))
		if _player.current_animation_position >= to - 0.001 and to > from:
			_player.seek(from, true)
	_timeline.time = _player.current_animation_position
	_update_time_label()
	# let the Studio's sliders follow what the AnimationPlayer sets
	var m := _motion()
	for c: Dictionary in m.get("curves", []):
		var pid := String(c["param"])
		if set_slider.is_valid():
			set_slider.call(pid, float(view.figure.get("parameters/" + pid)))


func _on_save_animation() -> void:
	var id := _selected_meta(_list_motions)
	if document == null or id.is_empty():
		_status.text = "Select a motion first."
		return
	if _save_dialog == null:
		_save_dialog = FileDialog.new()
		_save_dialog.access = FileDialog.ACCESS_RESOURCES
		_save_dialog.file_mode = FileDialog.FILE_MODE_SAVE_FILE
		_save_dialog.title = "Save the motion as a Godot Animation"
		_save_dialog.add_filter("*.tres ; Animation resource")
		_save_dialog.file_selected.connect(save_animation)
		add_child(_save_dialog)
	_save_dialog.current_file = "%s_%s.tres" % [document.path.get_file().get_basename(), id]
	_save_dialog.popup_centered_ratio(0.5)


## Writes the selected motion as an Animation resource. Its tracks use ".:parameters/<slider>", so the AnimationPlayer's root
## must be the [PuppeteerFigure] node (or give another path with [method PuppeteerDocument.motion_animation]).
func save_animation(path: String) -> bool:
	var anim := document.motion_animation(_selected_meta(_list_motions), NodePath(".")) if document != null else null
	if anim == null:
		return false
	var err := ResourceSaver.save(anim, path)
	_status.text = "Saved %s." % path.get_file() if err == OK else "Could not save %s (error %d)." % [path.get_file(), err]
	return err == OK
