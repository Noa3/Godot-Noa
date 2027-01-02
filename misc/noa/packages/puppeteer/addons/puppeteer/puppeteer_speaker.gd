@tool
@icon("res://addons/puppeteer/icons/puppeteer_figure.svg")
class_name PuppeteerSpeaker
extends Node
## Lets a [PuppeteerFigure] speak: plays a sound and moves the mouth with it, and plays expression and motion cues at the
## right moments.
##
## [codeblock]
## $Speaker.figure = $Figure
## $Speaker.speak(preload("res://voice/hello.wav"), "res://voice/hello.vowels.json", "res://voice/hello.cues.json")
## [/codeblock]
##
## Without a vowel file the mouth opens and closes with the loudness of the sound (a WAV file is read for that); with one
## it takes the shape of each vowel (see [PuppeteerLipTrack] for the file). The mouth and the cues are known before the
## sound starts, so the mouth is not late: it runs [member lead] seconds ahead of the sound.
## Cue lines, see [PuppeteerSpeechCues].

signal started
signal finished
## One warning per problem with the vowel or cue file, as text (also printed with push_warning).
signal warning(text: String)

## The figure that speaks.
@export var figure: PuppeteerFigure
@export var stream: AudioStream
## A vowel file for [member stream]. "" = look for the sound's own path with ".vowels.json" instead of its extension.
@export_file("*.json") var vowels_file := ""
## A cue file for [member stream]. "" = look for the sound's own path with ".cues.json".
@export_file("*.json") var cues_file := ""
@export var autoplay := false
@export var bus := &"Master"
@export_range(-60.0, 24.0, 0.1) var volume_db := 0.0
@export_group("Mouth")
## Scales the opening (1 = as analyzed).
@export_range(0.0, 2.0, 0.01, "or_greater") var open_gain := 1.0
## How far the mouth form follows the vowels (0 = the form stays where it is).
@export_range(0.0, 1.0, 0.01) var form_amount := 0.7
## Without a vowel file, find the vowels in the sound itself ([PuppeteerVowelDetector], approximate). It runs on a worker thread
## while the sound is already playing: the mouth follows the loudness until the result is ready (about half the length of the
## sound in seconds), then takes the shapes of the vowels. For a sound you play often, make the vowel file once instead
## ([code]puppet_cli.gd vowels[/code]) and keep it beside the sound.
@export var detect_vowels := false
## The language group the vowels are tuned for: "japanese" (the original; its "e" is close-mid) or "european" (also finds the open "e"
## of German, English or French, as in "bed" or "Bett"). Only used with [member detect_vowels].
@export_enum("japanese", "european") var vowel_profile := "japanese"
## How long a found vowel is kept over a gap, in seconds. 0.06 since Puppeteer 0.28.6; set 0.12 for the steadier mouth of the older detector.
## Only used with [member detect_vowels].
@export_range(0.0, 0.5, 0.01) var vowel_hold := 0.06
## The mouth runs this many seconds ahead of the sound.
@export_range(0.0, 0.2, 0.001) var lead := 0.02
## Width of the smoothing window in seconds.
@export_range(0.02, 0.3, 0.001) var smooth := 0.08

var _vowel_task := -1
var _vowel_cancel := false
var _vowel_result := {}
var _vowel_sound: AudioStream
var _player: AudioStreamPlayer
var _track: PuppeteerLipTrack
var _cues: PuppeteerSpeechCues
var _clock := 0.0
var _speaking := false
var _next_motion := 0
## Marks "no expression cue has run yet". Not a NUL character: the GDScript tokenizer prints an error for "\u0000" every time the script
## is parsed, which put a red dot on the editor's Console as soon as the Studio loaded this script.
const NO_EXPRESSION := "\u0001"

var _last_expression := NO_EXPRESSION
var _expression_before := ""


func _ready() -> void:
	if Engine.is_editor_hint():
		return
	_player = AudioStreamPlayer.new()
	_player.name = "Voice"
	add_child(_player, false, Node.INTERNAL_MODE_FRONT)
	_player.finished.connect(_on_player_finished)
	if autoplay and stream != null:
		speak(stream, vowels_file, cues_file)


## Starts [param sound]. [param vowels] and [param cues] are file paths, or already read data (a vowel [Dictionary], a cue
## [Array]); "" and null = look beside the sound's own file, then do without. Stops what is playing first.
## Returns false if there is nothing to play (no figure, no sound).
func speak(sound: AudioStream = null, vowels: Variant = "", cues: Variant = "") -> bool:
	stop()
	if sound == null:
		sound = stream
	if sound == null:
		return false
	if _player == null:
		_player = AudioStreamPlayer.new()
		_player.name = "Voice"
		add_child(_player, false, Node.INTERNAL_MODE_FRONT)
		_player.finished.connect(_on_player_finished)
	var warnings := PackedStringArray()
	_track = _make_track(sound, vowels, warnings)
	if detect_vowels and _track != null and not _track.has_vowels:
		_start_vowel_task(sound)
	var known_expressions: Variant = null
	var known_motions: Variant = null
	if figure != null:
		known_expressions = figure.get_expressions()
		known_motions = figure.get_motions()
	_cues = _make_cues(sound, cues, known_expressions, known_motions, warnings)
	for text in warnings:
		push_warning("PuppeteerSpeaker: " + text)
		warning.emit(text)
	_next_motion = 0
	_last_expression = NO_EXPRESSION
	_expression_before = figure.expression if figure != null else ""
	_player.stream = sound
	_player.bus = bus
	_player.volume_db = volume_db
	_player.play()
	_clock = 0.0
	_speaking = true
	started.emit()
	return true


func stop() -> void:
	if _player != null and _player.playing:
		_player.stop()
	_cancel_vowel_task()
	_finish(false)


func _start_vowel_task(sound: AudioStream) -> void:
	var errors := []
	var pcm := PuppeteerLipTrack.decode_wav(sound, errors)
	if pcm.is_empty():
		return
	_vowel_sound = sound
	_vowel_cancel = false
	_vowel_result = {}
	var rate := float((sound as AudioStreamWAV).mix_rate)
	var profile := vowel_profile
	var hold := vowel_hold
	_vowel_task = WorkerThreadPool.add_task(func() -> void:
		_vowel_result = PuppeteerVowelDetector.analyze_pcm(pcm, rate, {"profile": profile, "hold": hold, "progress": func(_p: float) -> bool: return _vowel_cancel}))


func _cancel_vowel_task() -> void:
	if _vowel_task < 0:
		return
	_vowel_cancel = true
	WorkerThreadPool.wait_for_task_completion(_vowel_task)
	_vowel_task = -1
	_vowel_result = {}


## Takes over the vowels the worker found, once it is done.
func _poll_vowel_task() -> void:
	if _vowel_task < 0 or not WorkerThreadPool.is_task_completed(_vowel_task):
		return
	WorkerThreadPool.wait_for_task_completion(_vowel_task)
	_vowel_task = -1
	if _vowel_result.is_empty():
		_vowel_result = {}
		return
	var track := PuppeteerLipTrack.from_timeline_and_stream(_vowel_result, _vowel_sound, {"lead": lead, "smooth": smooth})
	_vowel_result = {}
	if track != null and _speaking:
		_track = track


func is_speaking() -> bool:
	return _speaking


## Seconds of the sound played so far (0 while nothing speaks).
func get_position() -> float:
	return _clock if _speaking else 0.0


func _process(delta: float) -> void:
	if not _speaking:
		return
	# The playback position moves in steps of the audio buffer; the time since the last mix smooths it, and the output
	# latency is taken off, so the mouth matches what the player hears.
	var t := _player.get_playback_position() + AudioServer.get_time_since_last_mix() - AudioServer.get_output_latency()
	_clock = maxf(t, _clock) if _player.playing else _clock + delta
	_poll_vowel_task()
	if figure == null:
		return
	if _track != null:
		var m := _track.sample(_clock)
		figure.set_voice(m.x * open_gain, m.y * form_amount, m.z)
	_run_cues()


func _run_cues() -> void:
	if _cues == null:
		return
	if not _cues.expressions.is_empty():
		var e := _cues.expression_at(_clock)
		if e != _last_expression and (not _cues.expressions.is_empty() and _clock >= float((_cues.expressions[0] as Dictionary)["t"])):
			_last_expression = e
			figure.expression = e
	while _next_motion < _cues.motions.size() and _clock >= float((_cues.motions[_next_motion] as Dictionary)["t"]):
		figure.play_motion(String((_cues.motions[_next_motion] as Dictionary)["motion"]))
		_next_motion += 1


func _on_player_finished() -> void:
	_finish(true)


func _finish(emit: bool) -> void:
	if not _speaking:
		return
	_speaking = false
	if figure != null and is_instance_valid(figure):
		figure.clear_voice()
		if _last_expression != NO_EXPRESSION:
			figure.expression = _expression_before
	if emit:
		finished.emit()


func _make_track(sound: AudioStream, vowels: Variant, warnings: PackedStringArray) -> PuppeteerLipTrack:
	var options := {"lead": lead, "smooth": smooth}
	var timeline: Variant = null
	if vowels is Dictionary:
		timeline = vowels
	else:
		var path := String(vowels) if vowels is String and not (vowels as String).is_empty() else vowels_file
		if path.is_empty():
			path = _beside(sound, ".vowels.json")
		if not path.is_empty() and FileAccess.file_exists(path):
			var parsed: Variant = JSON.parse_string(FileAccess.get_file_as_string(path))
			timeline = parsed if parsed is Dictionary else false
	var track := PuppeteerLipTrack.from_timeline_and_stream(timeline, sound, options)
	if track == null:
		warnings.append("no mouth: the sound is not a WAV that can be read and there is no vowel file")
		return null
	# a missing vowel file is the normal case for a sound without analysis: do not warn about that one
	for w in track.warnings:
		if not w.begins_with("no vowel file"):
			warnings.append(w)
	return track


func _make_cues(sound: AudioStream, cues: Variant, known_expressions: Variant, known_motions: Variant, warnings: PackedStringArray) -> PuppeteerSpeechCues:
	var data: Variant = null
	if cues is Array:
		data = cues
	else:
		var path := String(cues) if cues is String and not (cues as String).is_empty() else cues_file
		if path.is_empty():
			path = _beside(sound, ".cues.json")
		if path.is_empty() or not FileAccess.file_exists(path):
			return null
		data = JSON.parse_string(FileAccess.get_file_as_string(path))
	var out := PuppeteerSpeechCues.parse(data, known_expressions, known_motions)
	warnings.append_array(out.warnings)
	return out


func _beside(sound: AudioStream, suffix: String) -> String:
	var p := sound.resource_path
	if p.is_empty():
		return ""
	return p.get_basename() + suffix


func _exit_tree() -> void:
	_cancel_vowel_task()
	if _speaking:
		stop()
