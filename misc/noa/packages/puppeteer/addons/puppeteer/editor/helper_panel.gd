@tool
class_name PuppeteerHelperPanel
extends PuppeteerTimedPanel
## The "Helper" tab: the optional AI helper. Off until the person turns it on (Set up...). Then: describe what you want, press
## "Write commission", give the folder to an AI agent of your own choice, and results ("takes") that the agent leaves in the folder
## show up here after a strict check. A result changes nothing until you press "Accept"; Accept is one Undo step.
## Puppeteer never starts an agent and never sends anything anywhere.

## Wanted: the text of the open notes for a revision (Callable() -> String, "" if there are none).
var notes_text: Callable
## Where commissions are written (a test can point it elsewhere).
var root := PuppeteerCommission.ROOT

var _off_box: VBoxContainer
var _on_box: VBoxContainer
var _kind: OptionButton
var _title: LineEdit
var _description: TextEdit
var _status: Label
var _commissions: ItemList
var _takes: ItemList
var _detail: RichTextLabel
var _accept_btn: Button
var _reject_btn: Button
var _compare_btn: Button
var _preview: PuppeteerTakePreview
var _setup_dialog: ConfirmationDialog
var _setup_check: CheckBox
var _first_dialog: ConfirmationDialog
var _timer: Timer
var _checked := {} # take dir -> {stamp, result}
var _take_results := {} # list index -> result
var _pending_args := []


func _init() -> void:
	name = "Helper"
	_off_box = VBoxContainer.new()
	add_child(_off_box)
	var off_text := Label.new()
	off_text.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	off_text.text = tr("The AI helper is optional and off. It writes a folder for an AI agent of your own choice; Puppeteer never starts an agent or contacts a service.")
	_off_box.add_child(off_text)
	_off_box.add_child(_button(tr("Set up..."), tr("Read what the helper does and turn it on"), _show_setup))

	_on_box = VBoxContainer.new()
	add_child(_on_box)
	_status = Label.new()
	_status.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_status.text = tr("Describe what you want, then write a commission and give its folder to your AI agent.")
	_on_box.add_child(_status)
	_kind = OptionButton.new()
	_kind.add_item(tr("Add a rig to this figure"))
	_kind.set_item_metadata(0, "rig")
	_kind.add_item(tr("Revise from the open notes"))
	_kind.set_item_metadata(1, "revise")
	_kind.add_item(tr("Something else (my own words)"))
	_kind.set_item_metadata(2, "free")
	_on_box.add_child(_kind)
	_title = LineEdit.new()
	_title.placeholder_text = tr("short name of the commission")
	_on_box.add_child(_title)
	_description = TextEdit.new()
	_description.custom_minimum_size = Vector2(0, 110)
	_description.wrap_mode = TextEdit.LINE_WRAPPING_BOUNDARY
	_description.placeholder_text = tr("What do you want? For example: give her a blink and a head turn, the hair should sway.")
	_on_box.add_child(_description)
	var row := HBoxContainer.new()
	row.add_child(_button(tr("Write commission"), tr("Write the folder for your agent (nothing is sent)"), _on_write))
	row.add_child(_button(tr("Turn off"), tr("Turn the helper off again"), _on_turn_off))
	_on_box.add_child(row)
	_on_box.add_child(_label(tr("Commissions")))
	_commissions = ItemList.new()
	_commissions.custom_minimum_size = Vector2(0, 70)
	_commissions.item_selected.connect(func(_i: int) -> void: _show_takes())
	_on_box.add_child(_commissions)
	var crow := HBoxContainer.new()
	crow.add_child(_button(tr("Open folder"), tr("Show the selected commission's folder in the file manager"), _on_open_folder))
	crow.add_child(_button(tr("Copy instruction"), tr("Copy a sentence to give to your agent"), _on_copy))
	_on_box.add_child(crow)
	var rrow := HBoxContainer.new()
	rrow.add_child(_button(tr("Add revision from notes"), tr("Ask again in the selected commission, from your open notes (with a picture of each) and the figure as it is now. The text above is added in your own words."), _on_add_revision))
	_on_box.add_child(rrow)
	_on_box.add_child(_label(tr("Results (takes)")))
	_takes = ItemList.new()
	_takes.custom_minimum_size = Vector2(0, 70)
	_takes.item_selected.connect(func(_i: int) -> void: _show_detail())
	_on_box.add_child(_takes)
	_detail = RichTextLabel.new()
	_detail.fit_content = true
	_detail.custom_minimum_size = Vector2(0, 80)
	_detail.bbcode_enabled = false
	_on_box.add_child(_detail)
	var arow := HBoxContainer.new()
	_accept_btn = _button(tr("Accept"), tr("Replace the figure with this result (one Undo step)"), _on_accept)
	_reject_btn = _button(tr("Reject"), tr("Mark this result as rejected"), _on_reject)
	_compare_btn = _button(tr("Compare..."), tr("Show the current figure and this result side by side with the same sliders"), _on_compare)
	arow.add_child(_compare_btn)
	arow.add_child(_accept_btn)
	arow.add_child(_reject_btn)
	_on_box.add_child(arow)
	_timer = Timer.new()
	_timer.wait_time = 1.0
	_timer.timeout.connect(_poll)
	add_child(_timer)
	_update_visibility()


func _label(text: String) -> Label:
	var l := Label.new()
	l.text = text
	l.add_theme_color_override("font_color", Color(1.0, 0.78, 0.3))
	return l


func _ready() -> void:
	_timer.start()


func _update_visibility() -> void:
	var on := PuppeteerAiSettings.is_enabled()
	_off_box.visible = not on
	_on_box.visible = on


func refresh() -> void:
	_update_visibility()
	if not PuppeteerAiSettings.is_enabled():
		return
	var keep := _commission_dir()
	_commissions.clear()
	for c: Dictionary in PuppeteerCommission.list_commissions(root):
		var revisions := PuppeteerCommission.latest_revision(String(c["dir"]))
		_commissions.add_item(String(c["name"]) + ("   (%s)" % (tr("%d revisions") % revisions if revisions > 1 else tr("1 revision")) if revisions > 0 else ""))
		_commissions.set_item_metadata(_commissions.item_count - 1, String(c["dir"]))
	_select_by_meta(_commissions, keep)
	if _commissions.get_selected_items().is_empty() and _commissions.item_count > 0:
		_commissions.select(0)
	_show_takes()


func _commission_dir() -> String:
	return _selected_meta(_commissions)


# ---------------------------------------------------------------------------------------------------------------
# Turning it on and off

func _show_setup() -> void:
	if _setup_dialog == null:
		_setup_dialog = ConfirmationDialog.new()
		_setup_dialog.title = tr("AI helper")
		_setup_dialog.ok_button_text = tr("Turn on")
		_setup_dialog.min_size = Vector2i(640, 420)
		var box := VBoxContainer.new()
		var text := Label.new()
		text.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		text.custom_minimum_size = Vector2(600, 0)
		text.text = tr(PuppeteerAiSettings.setup_text())
		box.add_child(text)
		_setup_check = CheckBox.new()
		_setup_check.text = tr("I have read this")
		box.add_child(_setup_check)
		_setup_dialog.add_child(box)
		_setup_dialog.confirmed.connect(func() -> void:
			if _setup_check.button_pressed:
				enable())
		add_child(_setup_dialog)
	_setup_check.button_pressed = false
	_setup_dialog.popup_centered()


func enable() -> void:
	PuppeteerAiSettings.set_enabled(true)
	refresh()


func _on_turn_off() -> void:
	PuppeteerAiSettings.set_enabled(false)
	_update_visibility()


# ---------------------------------------------------------------------------------------------------------------
# Writing a commission

func _on_write() -> void:
	if document == null:
		_status.text = tr("Open a figure first.")
		return
	if not PuppeteerAiSettings.first_send_confirmed():
		if _first_dialog == null:
			_first_dialog = ConfirmationDialog.new()
			_first_dialog.title = tr("Before the first commission")
			_first_dialog.dialog_text = tr(PuppeteerAiSettings.first_send_text())
			_first_dialog.dialog_autowrap = true
			_first_dialog.confirmed.connect(func() -> void:
				PuppeteerAiSettings.confirm_first_send()
				_write_with_pictures())
			add_child(_first_dialog)
		_first_dialog.popup_centered(Vector2i(560, 220))
		return
	_write_with_pictures()


func _write_with_pictures() -> void:
	var kind := String(_kind.get_item_metadata(_kind.selected))
	var pictures := await _capture_pictures() if kind == "revise" else {}
	write_commission(pictures)


## A picture of the figure in the pose of each open note (note id -> Image). Empty without a renderer.
func _capture_pictures() -> Dictionary:
	var out := {}
	if document == null:
		return out
	_status.text = tr("Taking pictures of the notes...")
	for n: Dictionary in document.document.get("notes", []):
		if bool(n.get("done", false)):
			continue
		var img: Image = await PuppeteerFramePicture.capture(self, document, n)
		if img != null:
			out[String(n["id"])] = img
	return out


## Writes the commission folder from the form. [param pictures] are pictures of the open notes (note id -> Image) for a revision.
## Returns the result of [method PuppeteerCommission.create].
func write_commission(pictures := {}) -> Dictionary:
	var kind := String(_kind.get_item_metadata(_kind.selected))
	var notes := ""
	if kind == "revise" and document != null and (document.document.get("notes", []) as Array).any(func(n: Dictionary) -> bool: return not bool(n.get("done", false))):
		notes = PuppeteerCommission.notes_brief(document, _figure_name(), pictures)
	var title := _title.text if not _title.text.strip_edges().is_empty() else _description.text.left(30)
	var result := PuppeteerCommission.create(title, kind, _description.text, document, notes, root, pictures)
	if result["ok"]:
		_status.text = tr("Written: %s. Give this folder to your AI agent and ask it to read BRIEF.md. Results show up below.") % String(result["dir"]).get_file()
		_description.text = ""
		_title.text = ""
		refresh()
		_select_by_meta(_commissions, result["dir"])
		_show_takes()
	else:
		_status.text = String(result["error"])
	return result


func _figure_name() -> String:
	return document.path.get_file().get_basename() if document != null and document.path != "" else "the figure"


func _on_add_revision() -> void:
	_add_revision_with_pictures()


func _add_revision_with_pictures() -> void:
	var pictures := await _capture_pictures()
	add_revision(pictures)


## Writes a new revision request into the selected commission from the open notes (see [method PuppeteerCommission.add_revision]).
func add_revision(pictures := {}) -> Dictionary:
	var dir := _commission_dir()
	if dir == "":
		_status.text = tr("Select a commission first.")
		return {"ok": false}
	var result := PuppeteerCommission.add_revision(dir, document, _description.text, pictures, _figure_name())
	if result["ok"]:
		_status.text = tr("Written: revision-%d.md in %s. Give the folder to your AI agent again.") % [result["number"], dir.get_file()]
		_description.text = ""
		refresh()
		_select_by_meta(_commissions, dir)
	else:
		_status.text = String(result["error"])
	return result


func _on_open_folder() -> void:
	var dir := _commission_dir()
	if dir != "":
		OS.shell_show_in_file_manager(ProjectSettings.globalize_path(dir))


func _on_copy() -> void:
	if _commission_dir() != "":
		DisplayServer.clipboard_set(PuppeteerCommission.instruction_text(_commission_dir()))
		_status.text = tr("Copied. Paste it into your agent when it is open in the folder.")


# ---------------------------------------------------------------------------------------------------------------
# Results

func _poll() -> void:
	if not PuppeteerAiSettings.is_enabled() or not is_visible_in_tree() or _commission_dir() == "":
		return
	_show_takes(true)


## Looks at the takes now (what the timer does every second); public so a test does not have to wait.
func _poll_for_test() -> void:
	_show_takes()


func _show_takes(quiet := false) -> void:
	var dir := _commission_dir()
	var keep := _selected_meta(_takes)
	var infos := PuppeteerCommission.list_takes(dir) if dir != "" else []
	var sig := str(infos.map(func(i: Dictionary) -> Array: return [i["name"], i["ready"], i["rejected"]]))
	if quiet and sig == str(_takes.get_meta("sig", "")):
		return
	_takes.set_meta("sig", sig)
	_takes.clear()
	_take_results.clear()
	for info: Dictionary in infos:
		var state := tr("rejected") if info["rejected"] else (tr("working...") if not info["ready"] else "")
		var result := {}
		if info["ready"] and not info["rejected"]:
			result = _check_cached(info["dir"])
			state = tr("ready") if result["ok"] else tr("has problems")
		_takes.add_item("%s   %s" % [info["name"], state])
		_takes.set_item_metadata(_takes.item_count - 1, String(info["dir"]))
		_take_results[String(info["dir"])] = {"info": info, "result": result}
	_select_by_meta(_takes, keep)
	_show_detail()


func _check_cached(take_dir: String) -> Dictionary:
	var stamp := FileAccess.get_modified_time(take_dir.path_join(PuppeteerTakeCheck.FIGURE_FILE))
	if _checked.has(take_dir) and _checked[take_dir]["stamp"] == stamp:
		return _checked[take_dir]["result"]
	var result := PuppeteerTakeCheck.check_take(take_dir)
	_checked[take_dir] = {"stamp": stamp, "result": result}
	return result


func _show_detail() -> void:
	var dir := _selected_meta(_takes)
	_accept_btn.disabled = true
	_compare_btn.disabled = true
	_reject_btn.disabled = dir == ""
	if dir == "" or not _take_results.has(dir):
		_detail.text = ""
		return
	var entry: Dictionary = _take_results[dir]
	var info: Dictionary = entry["info"]
	var result: Dictionary = entry["result"]
	var lines := PackedStringArray()
	if info["rejected"]:
		lines.append(tr("You rejected this result."))
		_reject_btn.disabled = true
	elif not info["ready"]:
		lines.append(tr("The helper has not said it is finished (no READY file yet)."))
	elif not result["ok"]:
		lines.append(tr("This result has problems and cannot be used:"))
		for e in result["errors"]:
			lines.append("- " + e)
	else:
		lines.append(tr("What this result changes:"))
		var errors := []
		var taken := PuppeteerDocument.load_file(result["figure"], errors)
		if taken != null and document != null:
			for l in PuppeteerCommission.diff_summary(document.document, taken.document, document.images, taken.images):
				lines.append("- " + l)
		if String(result["report"]) != "":
			lines.append("")
			lines.append(tr("The helper's report:"))
			lines.append(String(result["report"]))
		_accept_btn.disabled = document == null
		_compare_btn.disabled = document == null
	_detail.text = "\n".join(lines)


## Opens the side-by-side comparison of the selected result with the open figure.
func _on_compare() -> void:
	var dir := _selected_meta(_takes)
	if document == null or dir == "" or not _take_results.has(dir) or not _take_results[dir]["result"].get("ok", false):
		return
	var taken := PuppeteerDocument.load_file(_take_results[dir]["result"]["figure"], [])
	if taken == null:
		return
	if is_instance_valid(_preview):
		_preview.get_parent().queue_free()
	var others := {}
	for other: String in _take_results:
		if other != dir and _take_results[other]["result"].get("ok", false):
			others[other.get_file()] = String(_take_results[other]["result"]["figure"])
	_preview = PuppeteerTakePreview.open_window(self, document, taken, dir.get_file(), true, others)
	_preview.accept_requested.connect(func() -> void:
		_on_accept()
		_preview.get_parent().queue_free())


func _on_accept() -> void:
	var dir := _selected_meta(_takes)
	if document == null or dir == "":
		return
	var res := document.accept_take(dir)
	_status.text = tr("Accepted %s. Undo takes it back.") % dir.get_file() if res["ok"] else "\n".join(res["errors"])


func _on_reject() -> void:
	var dir := _selected_meta(_takes)
	if dir != "" and PuppeteerCommission.mark_rejected(dir):
		_checked.erase(dir)
		_show_takes()
