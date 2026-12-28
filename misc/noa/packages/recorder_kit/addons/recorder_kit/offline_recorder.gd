class_name OfflineRecorder
extends Node
## Offline recording: every frame is rendered completely, however long it takes, and the game advances by exactly
## one frame time between frames, so the result is perfect even for scenes the computer cannot run in real time.
## Audio is recorded in sync.
##
## It drives the Movie Maker of Godot-Noa, so the game has to be started with [code]--write-movie <file>[/code]
## (the editor does this when Movie Maker mode is on). The file extension chooses the format: [code].png[/code]
## writes numbered PNG files and a WAV file, [code].avi[/code] MJPEG, [code].ogv[/code] Theora and Vorbis.
## [codeblock]
## var rec := OfflineRecorder.new()
## rec.settings = RecorderSettings.new()
## rec.settings.size = Vector2i(3840, 2160)
## rec.settings.duration = 15.0
## rec.settings.samples_per_frame = 8
## add_child(rec)
## [/codeblock]

signal recording_started
signal recording_finished(frames: int)

var settings := RecorderSettings.new()

var _mc: Object
var _rig: CaptureRig
var _game_time := 0.0
var _started := false
var _finished := false
var _target_frames := 0
var _player: AnimationPlayer
var _ready_done := false


## True when this game was started with --write-movie, so recording is possible.
static func is_supported() -> bool:
	return Engine.has_singleton("MovieCapture") and Engine.get_singleton("MovieCapture").is_available()


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	process_priority = -1000
	if not is_supported():
		push_error("OfflineRecorder: Movie Maker is not active. Start the game with --write-movie <file> (and --fixed-fps N).")
		set_process(false)
		return
	_mc = Engine.get_singleton("MovieCapture")
	_mc.stop() # Recording starts when the settings say so.
	_mc.samples_per_frame = settings.samples_per_frame
	_mc.shutter = settings.shutter
	_mc.settle_frames = settings.settle_frames
	_target_frames = int(round(settings.duration * _mc.get_fps()))
	# The main scene is added after the autoloads are ready: wait one frame so that node paths can be resolved.
	await get_tree().process_frame

	var window_size := Vector2i(get_tree().root.get_visible_rect().size)
	if settings.source == RecorderSettings.Source.GAME:
		if settings.size.x > 0 and settings.size.y > 0:
			_mc.output_size = settings.size
			# Use a window of the movie size when the system allows it: the game is then rendered at that size, not scaled.
			get_window().size = settings.size
	else:
		_rig = CaptureRig.new()
		add_child(_rig)
		_rig.setup(settings, window_size)
		_mc.source_viewport = _rig.get_rid()
		_mc.output_size = _rig.viewport.size

	if settings.start_on == RecorderSettings.StartOn.ANIMATION or settings.stop_on == RecorderSettings.StopOn.ANIMATION_END:
		_player = get_node_or_null(settings.animation_player_path) as AnimationPlayer
		if _player == null:
			_player = _find_player()
		if _player == null:
			push_error("OfflineRecorder: AnimationPlayer not found: %s" % settings.animation_player_path)
		else:
			if settings.start_on == RecorderSettings.StartOn.ANIMATION:
				_player.animation_started.connect(func(_n): start_recording())
			if settings.stop_on == RecorderSettings.StopOn.ANIMATION_END:
				_player.animation_finished.connect(func(_n): stop_recording())
	_ready_done = true


func _find_player() -> AnimationPlayer:
	var scene := get_tree().current_scene
	if scene and scene.has_node(settings.animation_player_path):
		return scene.get_node(settings.animation_player_path) as AnimationPlayer
	return get_tree().root.get_node_or_null(settings.animation_player_path) as AnimationPlayer


func _process(delta: float) -> void:
	if _finished or not _ready_done:
		return
	_game_time += delta
	if not _mc.is_available():
		# The engine closed the movie: the writer failed (see the error above) or the disk is nearly full.
		_finished = true
		recording_finished.emit(_mc.get_frames_written())
		if settings.quit_when_done:
			get_tree().quit()
		return
	if not _started:
		if settings.start_on == RecorderSettings.StartOn.TIME and _game_time + 0.0001 >= settings.start_time:
			start_recording()
		return
	if settings.stop_on == RecorderSettings.StopOn.DURATION and _mc.get_frames_written() >= _target_frames:
		stop_recording()


func start_recording() -> void:
	if _started or _finished or _mc == null:
		return
	_started = true
	_mc.start()
	recording_started.emit()


func stop_recording() -> void:
	if _finished or _mc == null:
		return
	_finished = true
	_mc.stop()
	# The movie frame in progress is completed by the engine; wait for it before the file is closed.
	while _mc.is_recording():
		await get_tree().process_frame
	var frames: int = _mc.get_frames_written()
	_mc.finish()
	recording_finished.emit(frames)
	if settings.quit_when_done:
		get_tree().quit()
