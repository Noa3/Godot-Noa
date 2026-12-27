@tool
class_name PuppeteerNotesPanel
extends PuppeteerTimedPanel
## The "Notes" tab: pin a remark on the figure while the sliders (and a paused motion) show the problem, e.g. "the eyelid sticks out
## when she looks down". "Pin a note" then click the figure; the note remembers the place, the layer under it and the pose.
## Selecting a note brings the sliders back to its pose. "Write brief..." makes a text of the open notes for whoever redraws or
## re-rigs the figure. The notes are saved with the figure.

## Wanted: which motion is paused and when ({id, time} or {}): Callable() -> Dictionary. Optional.
var current_motion: Callable

var _list_notes: ItemList
var _pin_button: Button
var _text: TextEdit
var _done: CheckBox
var _status: Label
var _save_dialog: FileDialog


func _init() -> void:
	name = "Notes"
	_status = Label.new()
	_status.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_status.text = "Pose the sliders so the problem shows, press \"Pin a note\" and click the figure."
	add_child(_status)
	_pin_button = Button.new()
	_pin_button.text = "Pin a note"
	_pin_button.toggle_mode = true
	_pin_button.tooltip_text = "While this is on, a click on the figure pins a note there with the current pose of the sliders"
	_pin_button.toggled.connect(func(on: bool) -> void:
		if view != null:
			view.pin_mode = on)
	add_child(_pin_button)
	_list_notes = _list(120)
	_list_notes.item_selected.connect(func(_i: int) -> void: _on_selected())
	_text = TextEdit.new()
	_text.custom_minimum_size = Vector2(0, 90)
	_text.placeholder_text = "What should change?"
	_text.wrap_mode = TextEdit.LINE_WRAPPING_BOUNDARY
	_text.text_changed.connect(func() -> void:
		if not _building and document != null and _selected_meta(_list_notes) != "":
			document.set_note_text(_selected_meta(_list_notes), _text.text, "note_text_" + _selected_meta(_list_notes)))
	add_child(_text)
	_done = CheckBox.new()
	_done.text = "Done"
	_done.toggled.connect(func(on: bool) -> void:
		if not _building and document != null and _selected_meta(_list_notes) != "":
			document.set_note_done(_selected_meta(_list_notes), on))
	add_child(_done)
	var row := HBoxContainer.new()
	row.add_child(_button("Show pose", "Put the sliders back to the pose of the selected note", _on_show_pose))
	row.add_child(_button("Remove", "Remove the selected note", _on_remove))
	row.add_child(_button("Write brief...", "Write the open notes as a text file", _on_write_brief))
	add_child(row)


func refresh() -> void:
	if document == null:
		return
	_building = true
	var keep := _selected_meta(_list_notes)
	_list_notes.clear()
	var pins := []
	for n: Dictionary in document.document.get("notes", []):
		var number := _list_notes.item_count + 1
		var first_line := String(n["text"]).strip_edges().split("\n")[0]
		_list_notes.add_item("%d.  %s%s" % [number, "(done)  " if n.get("done", false) else "", first_line if first_line != "" else "(no text)"])
		_list_notes.set_item_metadata(_list_notes.item_count - 1, String(n["id"]))
		pins.append({"id": String(n["id"]), "point": Vector2(float(n["point"][0]), float(n["point"][1])), "number": number,
				"selected": String(n["id"]) == keep, "done": bool(n.get("done", false))})
	_select_by_meta(_list_notes, keep)
	if view != null:
		view.pins = pins
	_building = false
	_show_selected_fields()


func _note() -> Dictionary:
	return PuppeteerNotes.find(document.document, _selected_meta(_list_notes)) if document != null else {}


func _show_selected_fields() -> void:
	_building = true
	var n := _note()
	_text.editable = not n.is_empty()
	_done.disabled = n.is_empty()
	if n.is_empty():
		_text.text = ""
		_done.button_pressed = false
	else:
		if _text.text != String(n["text"]):
			_text.text = String(n["text"])
		_done.button_pressed = bool(n.get("done", false))
	_building = false


## Called by the Studio when the view reports a click in pin mode.
func on_pin_placed(point: Vector2, node_id: String) -> void:
	if document == null:
		return
	var motion: Dictionary = current_motion.call() if current_motion.is_valid() else {}
	var id := document.add_note("", point, node_id, _all_slider_values(), motion)
	if id == "":
		return
	_pin_button.button_pressed = false
	_select_by_meta(_list_notes, id)
	refresh()
	_status.text = "Pinned note %d. Type what should change." % PuppeteerNotes.number_of(document.document, id)
	_text.grab_focus()


func on_pin_clicked(id: String) -> void:
	_select_by_meta(_list_notes, id)
	refresh()
	_on_selected()


func _on_selected() -> void:
	_show_selected_fields()
	refresh_pins_only()
	_on_show_pose()


func refresh_pins_only() -> void:
	if view == null or document == null:
		return
	var keep := _selected_meta(_list_notes)
	var pins: Array = []
	for p: Dictionary in view.pins:
		var q := p.duplicate()
		q["selected"] = String(p["id"]) == keep
		pins.append(q)
	view.pins = pins


func _on_show_pose() -> void:
	var n := _note()
	if n.is_empty() or set_slider.is_null():
		return
	var pose := PuppeteerNotes.full_pose(document.document, n)
	for pid: String in pose:
		set_slider.call(pid, float(pose[pid]))


func _on_remove() -> void:
	var id := _selected_meta(_list_notes)
	if document != null and id != "":
		document.remove_note(id)


func _on_write_brief() -> void:
	if document == null:
		return
	if _save_dialog == null:
		_save_dialog = FileDialog.new()
		_save_dialog.access = FileDialog.ACCESS_FILESYSTEM
		_save_dialog.file_mode = FileDialog.FILE_MODE_SAVE_FILE
		_save_dialog.title = "Write the open notes as a text file"
		_save_dialog.add_filter("*.md ; Markdown text")
		_save_dialog.file_selected.connect(write_brief)
		add_child(_save_dialog)
	_save_dialog.current_file = "%s_notes.md" % document.path.get_file().get_basename()
	_save_dialog.popup_centered_ratio(0.5)


## Writes the open notes as a text file (see [method PuppeteerNotes.brief]). Returns true if it worked.
func write_brief(path: String) -> bool:
	if document == null:
		return false
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f == null:
		_status.text = "Cannot write %s (error %d)." % [path.get_file(), FileAccess.get_open_error()]
		return false
	f.store_string(PuppeteerNotes.brief(document.document, document.path.get_file().get_basename()))
	f.close()
	_status.text = "Wrote %s." % path.get_file()
	return true
