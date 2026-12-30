class_name PuppeteerVoiceBox
extends VBoxContainer
## The "Voice" box in the Studio's Test step: try a figure with a real voice. Open a WAV file, let the studio find the vowels in it
## (it takes a while for a long sound, so it runs in the background), hear it with the figure's mouth moving, and save the result as a
## vowel file beside the sound (`voice.vowels.json`), which a game's [PuppeteerSpeaker] then finds by itself.
##
## Editor code: it is not part of an exported game.

## Where the sound plays and the mouth moves ([PuppeteerSpeaker], set by the Studio).
var speaker: PuppeteerSpeaker
## Called with a line of text for the Studio's status bar.
var status := Callable()
## Called before the voice is played (the Studio points the speaker at the figure on screen there).
var prepare := Callable()

## Path of the open sound ("" = none) and the sound itself.
var path := ""
var stream: AudioStreamWAV
## The vowel data of [member stream] (a vowel file's content), empty until found or loaded from a file.
var timeline := {}
## [constant PuppeteerVowelDetector.JAPANESE] or [constant PuppeteerVowelDetector.EUROPEAN].
var profile := PuppeteerVowelDetector.EUROPEAN

var _head: Label
var _open_btn: Button
var _file_label: Label
var _profile_option: OptionButton
var _find_btn: Button
var _save_btn: Button
var _speak_btn: Button
var _progress: ProgressBar
var _dialog: FileDialog
var _task := -1
var _cancel := false
var _result := {}
var _done := 0.0 # written by the worker, read by the main thread: a float is enough for a progress bar
var _enabled := true


func _init() -> void:
	name = "VoiceBox"
	_head = Label.new()
	_head.text = "Voice"
	_head.add_theme_font_size_override("font_size", 15)
	add_child(_head)
	var row := HBoxContainer.new()
	add_child(row)
	_open_btn = Button.new()
	_open_btn.text = "Open a voice (WAV)..."
	_open_btn.tooltip_text = "Try the figure with a real voice: a WAV file (8 or 16 bit)"
	_open_btn.pressed.connect(_on_open_pressed)
	row.add_child(_open_btn)
	_file_label = Label.new()
	_file_label.text = "No voice open."
	_file_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_file_label.custom_minimum_size.x = 220
	add_child(_file_label)
	var prow := HBoxContainer.new()
	add_child(prow)
	var plabel := Label.new()
	plabel.text = "Vowels of"
	prow.add_child(plabel)
	_profile_option = OptionButton.new()
	_profile_option.add_item("German, English, French...", 0)
	_profile_option.add_item("Japanese", 1)
	_profile_option.tooltip_text = "Which vowels the detector is tuned for. The first also finds the open e (as in \"bed\", \"Bett\")."
	_profile_option.item_selected.connect(_on_profile_selected)
	prow.add_child(_profile_option)
	_find_btn = Button.new()
	_find_btn.text = "Find the vowels"
	_find_btn.tooltip_text = "Looks for a, i, u, e and o in the voice, so the mouth takes their shapes. Runs in the background; about half the length of the sound."
	_find_btn.pressed.connect(start_analysis)
	add_child(_find_btn)
	_progress = ProgressBar.new()
	_progress.min_value = 0.0
	_progress.max_value = 1.0
	_progress.show_percentage = false
	_progress.custom_minimum_size.y = 8
	_progress.visible = false
	add_child(_progress)
	_speak_btn = Button.new()
	_speak_btn.text = "Speak the voice"
	_speak_btn.tooltip_text = "Plays the voice and moves the mouth with it (with the vowels once they are found, else with the loudness)"
	_speak_btn.pressed.connect(speak)
	add_child(_speak_btn)
	_save_btn = Button.new()
	_save_btn.text = "Save the vowel file"
	_save_btn.tooltip_text = "Writes voice.vowels.json beside the sound: a game's speaker finds it there without any setup"
	_save_btn.pressed.connect(save_vowel_file)
	add_child(_save_btn)
	set_process(false)
	_update()


func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE:
		_stop_task()


## The colour of the heading (the Studio uses its accent colour for all headings).
func set_accent(color: Color) -> void:
	_head.add_theme_color_override("font_color", color)


## Switches the buttons that need a figure on screen.
func set_enabled(on: bool) -> void:
	_enabled = on
	_update()


func is_analysing() -> bool:
	return _task >= 0


## Opens a WAV file. Returns false (and says why in the status bar) if it cannot be used. A vowel file beside it is read too.
func load_voice(file: String) -> bool:
	_stop_task()
	var bytes := FileAccess.get_file_as_bytes(file)
	if bytes.is_empty():
		_say("%s cannot be read." % file.get_file())
		return false
	var wav := AudioStreamWAV.load_from_buffer(bytes)
	if wav == null:
		_say("%s is not a WAV file that can be read (8 or 16 bit)." % file.get_file())
		return false
	var errors := []
	if PuppeteerLipTrack.decode_wav(wav, errors).is_empty():
		_say("%s: %s" % [file.get_file(), str(errors[0]) if not errors.is_empty() else "there is no sound in it"])
		return false
	path = file
	stream = wav
	timeline = {}
	var beside := _vowel_file()
	if FileAccess.file_exists(beside):
		var parsed: Variant = JSON.parse_string(FileAccess.get_file_as_string(beside))
		var problems := []
		if parsed is Dictionary and PuppeteerLipTrack.from_timeline(parsed, problems) != null:
			timeline = parsed
	_update()
	_say("%s open (%.1f s). %s" % [file.get_file(), _seconds(), "Its vowel file was found beside it." if not timeline.is_empty() else "Press Find the vowels, or just speak it: the mouth then follows the loudness."])
	return true


## Starts looking for the vowels in the open voice, in the background. Returns false if there is no voice or it is already running.
func start_analysis() -> bool:
	if stream == null or _task >= 0:
		return false
	var pcm := PuppeteerLipTrack.decode_wav(stream, [])
	var rate := float(stream.mix_rate)
	var chosen := profile
	_cancel = false
	_result = {}
	_done = 0.0
	timeline = {}
	_task = WorkerThreadPool.add_task(func() -> void:
		_result = PuppeteerVowelDetector.analyze_pcm(pcm, rate, {"profile": chosen, "progress": func(p: float) -> bool:
			_done = p
			return _cancel}))
	_progress.value = 0.0
	_progress.visible = true
	set_process(true)
	_update()
	_say("Looking for the vowels...")
	return true


func _process(_delta: float) -> void:
	if _task < 0:
		set_process(false)
		return
	_progress.value = _done
	if WorkerThreadPool.is_task_completed(_task):
		WorkerThreadPool.wait_for_task_completion(_task)
		_task = -1
		timeline = _result
		_result = {}
		_progress.visible = false
		set_process(false)
		_update()
		if timeline.is_empty():
			_say("The search for the vowels was stopped.")
		else:
			_say("Vowels found. Speak the voice to see them, and save the vowel file to keep them.")


## Plays the open voice through the figure.
func speak() -> bool:
	if stream == null or speaker == null:
		return false
	if speaker.is_speaking():
		speaker.stop()
		_say("Stopped.")
		return true
	if prepare.is_valid():
		prepare.call()
	speaker.speak(stream, timeline if not timeline.is_empty() else "")
	_say("Speaking %s%s." % [path.get_file(), " with its vowels" if not timeline.is_empty() else ": the mouth follows the loudness"])
	return true


## Writes the vowel file beside the sound. Returns its path, "" if there is nothing to save or it could not be written.
func save_vowel_file() -> String:
	if timeline.is_empty() or path == "":
		return ""
	var target := _vowel_file()
	var file := FileAccess.open(target, FileAccess.WRITE)
	if file == null:
		_say("%s cannot be written." % target.get_file())
		return ""
	file.store_string(JSON.stringify(timeline))
	file.close()
	_say("Saved %s beside the voice." % target.get_file())
	return target


func _vowel_file() -> String:
	return path.get_basename() + ".vowels.json"


func _seconds() -> float:
	return float(PuppeteerLipTrack.decode_wav(stream, []).size()) / float(stream.mix_rate) if stream != null else 0.0


func _on_profile_selected(index: int) -> void:
	profile = PuppeteerVowelDetector.EUROPEAN if index == 0 else PuppeteerVowelDetector.JAPANESE
	if not timeline.is_empty() and _task < 0:
		timeline = {}
		_say("The vowels were found for the other language: press Find the vowels again.")
	_update()


func _on_open_pressed() -> void:
	if _dialog == null:
		_dialog = FileDialog.new()
		_dialog.access = FileDialog.ACCESS_FILESYSTEM
		_dialog.file_mode = FileDialog.FILE_MODE_OPEN_FILE
		_dialog.add_filter("*.wav", "WAV sound")
		_dialog.title = "Open a voice"
		_dialog.file_selected.connect(func(f: String) -> void: load_voice(f))
		add_child(_dialog)
	_dialog.popup_centered_ratio(0.6)


func _stop_task() -> void:
	if _task >= 0:
		_cancel = true
		WorkerThreadPool.wait_for_task_completion(_task)
		_task = -1
		_result = {}
		if _progress != null:
			_progress.visible = false


func _update() -> void:
	var has := stream != null
	_file_label.text = "%s, %.1f s%s" % [path.get_file(), _seconds(), (", vowels " + ("found" if not timeline.is_empty() else "not found yet"))] if has else "No voice open."
	_find_btn.disabled = not has or _task >= 0
	_speak_btn.disabled = not has or not _enabled
	_save_btn.disabled = timeline.is_empty() or _task >= 0
	_open_btn.disabled = _task >= 0
	_profile_option.disabled = _task >= 0


func _say(text: String) -> void:
	if status.is_valid():
		status.call(text)
