@tool
class_name RecorderDock
extends EditorDock
## The Recorder window: choose what to record, how, and where it goes. Games are recorded offline in a second
## process with the Movie Maker (every frame perfect); the editor 3D and 2D views are recorded live.

const _STATE_SECTION := "recorder_kit"

var plan := RecorderPlan.new()

var _source: OptionButton
var _source_path: LineEdit
var _size_preset: OptionButton
var _width: SpinBox
var _height: SpinBox
var _fps: SpinBox
var _format: OptionButton
var _start: SpinBox
var _duration: SpinBox
var _samples: SpinBox
var _shutter: SpinBox
var _settle: SpinBox
var _scene_current: CheckBox
var _out_dir: LineEdit
var _pattern: LineEdit
var _estimate: Label
var _hint: Label
var _status: Label
var _record_game: Button
var _record_editor: Button
var _picture: Button
var _open_folder: Button
var _confirm: ConfirmationDialog

var _game_pid := -1
var _game_output := ""
var _live: Object
var _live_output := ""
var _pending_action := ""


func _init() -> void:
	title = "Recorder"
	default_slot = EditorDock.DOCK_SLOT_RIGHT_BL
	available_layouts = EditorDock.DOCK_LAYOUT_VERTICAL | EditorDock.DOCK_LAYOUT_FLOATING
	_build()


func _ready() -> void:
	_load_state()
	_refresh()


func _row(parent: Control, text: String, control: Control) -> void:
	var l := Label.new()
	l.text = text
	parent.add_child(l)
	control.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	parent.add_child(control)


func _spin(min_v: float, max_v: float, step: float, suffix := "") -> SpinBox:
	var s := SpinBox.new()
	s.min_value = min_v
	s.max_value = max_v
	s.step = step
	s.suffix = suffix
	s.value_changed.connect(func(_v): _read_controls())
	return s


func _build() -> void:
	var scroll := ScrollContainer.new()
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	scroll.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	add_child(scroll)
	var box := VBoxContainer.new()
	box.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	scroll.add_child(box)

	var grid := GridContainer.new()
	grid.columns = 2
	box.add_child(grid)

	_source = OptionButton.new()
	for n in ["Game view", "Camera in the game", "One node (transparent background)", "Editor 3D view", "Editor 2D view"]:
		_source.add_item(n)
	_source.item_selected.connect(func(_i): _read_controls())
	_row(grid, "Source", _source)
	_source_path = LineEdit.new()
	_source_path.placeholder_text = "Node path, for example Player/Camera3D"
	_source_path.text_changed.connect(func(_t): _read_controls())
	_row(grid, "Path", _source_path)

	_size_preset = OptionButton.new()
	for p in RecorderPlan.SIZE_PRESETS:
		_size_preset.add_item(p["label"])
	_size_preset.add_item("Custom")
	_size_preset.item_selected.connect(_on_size_preset)
	_row(grid, "Size", _size_preset)
	var wh := HBoxContainer.new()
	_width = _spin(0, 16384, 1, " px")
	_height = _spin(0, 16384, 1, " px")
	_width.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_height.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	wh.add_child(_width)
	wh.add_child(_height)
	_row(grid, "Width x height", wh)
	_fps = _spin(1, 300, 1, " fps")
	_row(grid, "Frame rate", _fps)

	_format = OptionButton.new()
	for f in RecorderPlan.FORMATS:
		_format.add_item(f["label"])
	_format.item_selected.connect(func(_i): _read_controls())
	_row(grid, "Format", _format)

	_start = _spin(0, 36000, 0.1, " s")
	_row(grid, "Start at", _start)
	_duration = _spin(0.05, 36000, 0.05, " s")
	_row(grid, "Length", _duration)
	_samples = _spin(1, 256, 1)
	_samples.tooltip_text = "Pictures per frame that are averaged: motion blur and antialiasing."
	_row(grid, "Samples per frame", _samples)
	_shutter = _spin(0.01, 1.0, 0.01)
	_shutter.tooltip_text = "Open part of the frame time. 0.5 is the 180 degree shutter of film."
	_row(grid, "Shutter", _shutter)
	_settle = _spin(0, 4096, 1)
	_settle.tooltip_text = "Frames the game stands still before each picture, so path tracing and TAA converge."
	_row(grid, "Settle frames", _settle)

	_scene_current = CheckBox.new()
	_scene_current.text = "Run the scene being edited"
	_scene_current.toggled.connect(func(_b): _read_controls())
	box.add_child(_scene_current)

	grid = GridContainer.new()
	grid.columns = 2
	box.add_child(grid)
	_out_dir = LineEdit.new()
	_out_dir.text_changed.connect(func(_t): _read_controls())
	_row(grid, "Folder", _out_dir)
	_pattern = LineEdit.new()
	_pattern.tooltip_text = "{project} {date} {time} {n}"
	_pattern.text_changed.connect(func(_t): _read_controls())
	_row(grid, "File name", _pattern)

	_estimate = Label.new()
	_estimate.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	box.add_child(_estimate)
	_hint = Label.new()
	_hint.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_hint.add_theme_color_override("font_color", Color(0.9, 0.75, 0.3))
	box.add_child(_hint)

	_record_game = Button.new()
	_record_game.text = "Record the game (every frame perfect)"
	_record_game.pressed.connect(func(): _request("game"))
	box.add_child(_record_game)
	_record_editor = Button.new()
	_record_editor.text = "Record the editor view"
	_record_editor.toggle_mode = true
	_record_editor.pressed.connect(func(): _request("editor"))
	box.add_child(_record_editor)
	_picture = Button.new()
	_picture.text = "Take a picture"
	_picture.pressed.connect(func(): _request("picture"))
	box.add_child(_picture)
	_open_folder = Button.new()
	_open_folder.text = "Show the folder"
	_open_folder.pressed.connect(func(): OS.shell_show_in_file_manager(ProjectSettings.globalize_path(plan.output_dir)))
	box.add_child(_open_folder)
	_status = Label.new()
	_status.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	box.add_child(_status)

	_confirm = ConfirmationDialog.new()
	_confirm.confirmed.connect(func(): _run(_pending_action))
	add_child(_confirm)


func _on_size_preset(i: int) -> void:
	if i >= RecorderPlan.SIZE_PRESETS.size():
		return
	var s: Vector2i = RecorderPlan.SIZE_PRESETS[i]["size"]
	_width.set_value_no_signal(s.x)
	_height.set_value_no_signal(s.y)
	_read_controls()


func _read_controls() -> void:
	plan.source = _source.selected as RecorderPlan.Source
	plan.source_path = _source_path.text
	plan.size = Vector2i(int(_width.value), int(_height.value))
	_sync_preset()
	plan.fps = int(_fps.value)
	plan.format_id = RecorderPlan.FORMATS[_format.selected]["id"]
	plan.start_time = _start.value
	plan.duration = _duration.value
	plan.samples_per_frame = int(_samples.value)
	plan.shutter = _shutter.value
	plan.settle_frames = int(_settle.value)
	plan.run_current_scene = _scene_current.button_pressed
	plan.output_dir = _out_dir.text
	plan.name_pattern = _pattern.text
	_save_state()
	_refresh()


func _sync_preset() -> void:
	var idx := RecorderPlan.SIZE_PRESETS.size()
	for i in RecorderPlan.SIZE_PRESETS.size():
		if RecorderPlan.SIZE_PRESETS[i]["size"] == plan.size:
			idx = i
	_size_preset.select(idx)


func _write_controls() -> void:
	_source.select(plan.source)
	_source_path.text = plan.source_path
	_width.set_value_no_signal(plan.size.x)
	_height.set_value_no_signal(plan.size.y)
	_sync_preset()
	_fps.set_value_no_signal(plan.fps)
	for i in RecorderPlan.FORMATS.size():
		if RecorderPlan.FORMATS[i]["id"] == plan.format_id:
			_format.select(i)
	_start.set_value_no_signal(plan.start_time)
	_duration.set_value_no_signal(plan.duration)
	_samples.set_value_no_signal(plan.samples_per_frame)
	_shutter.set_value_no_signal(plan.shutter)
	_settle.set_value_no_signal(plan.settle_frames)
	_scene_current.set_pressed_no_signal(plan.run_current_scene)
	_out_dir.text = plan.output_dir
	_pattern.text = plan.name_pattern


func _load_state() -> void:
	var es := EditorInterface.get_editor_settings()
	var d = es.get_project_metadata(_STATE_SECTION, "plan", {})
	if d is Dictionary:
		plan.from_dict(d)
	_write_controls()


func _save_state() -> void:
	EditorInterface.get_editor_settings().set_project_metadata(_STATE_SECTION, "plan", plan.to_dict())


func _ffmpeg_path() -> String:
	return Engine.get_singleton("MovieCapture").find_ffmpeg() if Engine.has_singleton("MovieCapture") else ""


func _free_bytes() -> int:
	var dir := ProjectSettings.globalize_path(plan.output_dir)
	DirAccess.make_dir_recursive_absolute(dir)
	var d := DirAccess.open(dir)
	return d.get_space_left() if d else -1


func _refresh() -> void:
	var editor_src := plan.is_editor_source()
	var f := plan.format()
	var has_ffmpeg := not _ffmpeg_path().is_empty()
	_source_path.editable = plan.source == RecorderPlan.Source.CAMERA or plan.source == RecorderPlan.Source.NODE
	for c in [_start, _samples, _shutter, _settle]:
		c.editable = not editor_src
	_scene_current.disabled = editor_src
	var src_size := Vector2i(1920, 1080)
	var est := plan.estimate_bytes(src_size)
	var free := _free_bytes()
	var text := "About %s for %d frames" % [RecorderPlan.humanize(est), plan.frame_count()]
	if free >= 0:
		text += ", %s free on the disk" % RecorderPlan.humanize(free)
	_estimate.text = text + " (a rough guess, noisy or detailed pictures are larger)."
	_estimate.add_theme_color_override("font_color", Color(1, 0.5, 0.4) if free >= 0 and est > free * 0.8 else Color(0.8, 0.8, 0.8))
	var hint := ""
	if f["ffmpeg"] and not has_ffmpeg:
		hint = "This format needs ffmpeg, which is not installed. Installing it adds MP4, MKV and WebM files with sound and the AV1, VP9 and H.264 codecs (https://ffmpeg.org/download.html). Nothing is downloaded for you."
	elif f["note"] != "":
		hint = f["note"]
	elif plan.source == RecorderPlan.Source.GAME and plan.size.x > 0 and plan.format().get("kind") == "animation" and plan.fps > 50 and f["id"] == "gif":
		hint = "GIF stores at most 50 frames per second; every second picture is dropped."
	_hint.text = hint
	_hint.visible = hint != ""
	_record_game.disabled = editor_src or (f["ffmpeg"] and not has_ffmpeg) or _game_pid > 0
	_record_editor.disabled = not editor_src or not Engine.has_singleton("MovieCapture") or (f["ffmpeg"] and not has_ffmpeg and not _record_editor.button_pressed)
	_picture.disabled = false


func _request(action: String) -> void:
	_read_controls()
	if action == "editor" and _live != null:
		_stop_live()
		return
	if action != "picture" and plan.needs_size_confirmation(_free_bytes()):
		_pending_action = action
		_confirm.dialog_text = "This recording will be about %s (%s free). Start it?" % [RecorderPlan.humanize(plan.estimate_bytes()), RecorderPlan.humanize(maxi(_free_bytes(), 0))]
		_confirm.popup_centered()
		_record_editor.set_pressed_no_signal(false)
		return
	_run(action)


func _run(action: String) -> void:
	var project := ProjectSettings.globalize_path("res://").rstrip("/")
	var project_name: String = ProjectSettings.get_setting("application/config/name", "game")
	match action:
		"game":
			var out := ProjectSettings.globalize_path(plan.output_path(project_name))
			DirAccess.make_dir_recursive_absolute(out.get_base_dir())
			var scene := ""
			if plan.run_current_scene and EditorInterface.get_edited_scene_root():
				scene = EditorInterface.get_edited_scene_root().scene_file_path
			var args := plan.game_arguments(project, out, scene)
			_game_pid = OS.create_process(OS.get_executable_path(), args)
			_game_output = out
			_status.text = "Recording the game (process %d). It stops by itself after %s s of game time." % [_game_pid, plan.duration]
			set_process(true)
		"editor":
			_start_live(project_name)
		"picture":
			_take_picture(project_name)
	_refresh()


func _take_picture(project_name: String) -> void:
	if plan.is_editor_source():
		var vp: Viewport = EditorInterface.get_editor_viewport_3d(0) if plan.source == RecorderPlan.Source.EDITOR_3D else EditorInterface.get_editor_viewport_2d()
		var img := RecorderStills.grab(vp, plan.size)
		if img == null:
			_status.text = "The editor view has no picture yet."
			return
		var stem := plan.file_stem(project_name)
		var path := ProjectSettings.globalize_path(plan.output_dir).path_join(stem + ".png")
		var err := RecorderStills.save(img, path)
		_status.text = "Saved %s" % path if err == OK else "Could not save the picture (%s)." % error_string(err)
	else:
		# One frame of the game, in the same offline way as a video.
		var saved := plan.duration
		var saved_format := plan.format_id
		var saved_samples := plan.samples_per_frame
		plan.format_id = "png"
		plan.duration = 1.0 / plan.fps
		var out := ProjectSettings.globalize_path(plan.output_path(project_name))
		DirAccess.make_dir_recursive_absolute(out.get_base_dir())
		var scene := ""
		if plan.run_current_scene and EditorInterface.get_edited_scene_root():
			scene = EditorInterface.get_edited_scene_root().scene_file_path
		_game_pid = OS.create_process(OS.get_executable_path(), plan.game_arguments(ProjectSettings.globalize_path("res://").rstrip("/"), out, scene))
		_game_output = out
		plan.duration = saved
		plan.format_id = saved_format
		plan.samples_per_frame = saved_samples
		_status.text = "Taking a picture of the game (process %d)." % _game_pid
		set_process(true)


func _start_live(project_name: String) -> void:
	if not Engine.has_singleton("MovieCapture"):
		_status.text = "This build has no recorder module."
		return
	var vp: Viewport = EditorInterface.get_editor_viewport_3d(0) if plan.source == RecorderPlan.Source.EDITOR_3D else EditorInterface.get_editor_viewport_2d()
	var out := ProjectSettings.globalize_path(plan.output_path(project_name))
	DirAccess.make_dir_recursive_absolute(out.get_base_dir())
	_live = ClassDB.instantiate("LiveRecorder")
	var err: int = _live.start(out, {"fps": plan.fps, "size": plan.size, "source": vp.get_viewport_rid(), "audio": true})
	if err != OK:
		_status.text = "Could not start (%s)." % error_string(err)
		_live = null
		_record_editor.set_pressed_no_signal(false)
		return
	_live_output = out
	_record_editor.text = "Stop recording"
	_status.text = "Recording the editor view..."
	set_process(true)


func _stop_live() -> void:
	if _live == null:
		return
	var stats: Dictionary = _live.get_stats()
	_live.stop()
	_live = null
	_record_editor.text = "Record the editor view"
	_record_editor.set_pressed_no_signal(false)
	_status.text = "Saved %s (%d frames, %d repeated, %d skipped)." % [_live_output, stats.get("frames_written", 0), stats.get("frames_repeated", 0), stats.get("frames_skipped", 0)]
	_refresh()


func _process(_delta: float) -> void:
	if _live != null:
		var st: Dictionary = _live.get_stats()
		_status.text = "Recording the editor view: %.1f s, %d frames, %d skipped." % [st.get("seconds", 0.0), st.get("frames_written", 0), st.get("frames_skipped", 0)]
		if st.get("failed", false):
			_stop_live()
	if _game_pid > 0 and not OS.is_process_running(_game_pid):
		_status.text = "Done: %s" % _game_output
		_game_pid = -1
		_refresh()
	if _live == null and _game_pid < 0:
		set_process(false)
