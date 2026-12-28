class_name RecorderPlan
extends RefCounted
## What the Recorder window records and how it turns that into a file, a command line and an honest size estimate.
## Kept apart from the window so that scripts and tests can use it without any user interface.

enum Source { GAME, CAMERA, NODE, EDITOR_3D, EDITOR_2D }

## One entry per file format. kind: "sequence" (numbered pictures and a WAV file), "video" or "animation" (no sound).
## bytes_per_pixel_frame: rough size of one picture per pixel, for the estimate (depends on the content).
const FORMATS := [
	{"id": "ogv", "label": "OGV video (Theora, plays almost everywhere)", "ext": "ogv", "kind": "video", "bpp": 0.12, "ffmpeg": false, "note": ""},
	{"id": "webp", "label": "Animated WebP (small, with transparency, no sound)", "ext": "webp", "kind": "animation", "bpp": 0.08, "ffmpeg": false, "note": ""},
	{"id": "gif", "label": "GIF (palette, at most 50 fps, no sound)", "ext": "gif", "kind": "animation", "bpp": 0.2, "ffmpeg": false, "note": ""},
	{"id": "apng", "label": "Animated PNG (lossless, no sound)", "ext": "apng", "kind": "animation", "bpp": 1.2, "ffmpeg": false, "note": ""},
	{"id": "png", "label": "PNG pictures + WAV (lossless, large)", "ext": "png", "kind": "sequence", "bpp": 1.7, "ffmpeg": false, "note": ""},
	{"id": "jpg", "label": "JPG pictures + WAV", "ext": "jpg", "kind": "sequence", "bpp": 0.4, "ffmpeg": false, "note": ""},
	{"id": "avi", "label": "AVI (MJPEG, large)", "ext": "avi", "kind": "video", "bpp": 0.5, "ffmpeg": false, "note": ""},
	{"id": "webm", "label": "WebM (VP9, open codec)", "ext": "webm", "kind": "video", "bpp": 0.05, "ffmpeg": true, "note": ""},
	{"id": "mkv", "label": "MKV (AV1, open codec)", "ext": "mkv", "kind": "video", "bpp": 0.04, "ffmpeg": true, "note": ""},
	{"id": "mp4", "label": "MP4 (H.264, your ffmpeg)", "ext": "mp4", "kind": "video", "bpp": 0.06, "ffmpeg": true, "note": "H.264 and AAC are covered by patent pools; the license for that output is yours."},
	{"id": "mov", "label": "MOV (H.264, your ffmpeg)", "ext": "mov", "kind": "video", "bpp": 0.06, "ffmpeg": true, "note": "H.264 and AAC are covered by patent pools; the license for that output is yours."},
]

const SIZE_PRESETS := [
	{"label": "Size of the source", "size": Vector2i(0, 0)},
	{"label": "1280 x 720 (HD)", "size": Vector2i(1280, 720)},
	{"label": "1920 x 1080 (Full HD)", "size": Vector2i(1920, 1080)},
	{"label": "2560 x 1440 (QHD)", "size": Vector2i(2560, 1440)},
	{"label": "3840 x 2160 (4K)", "size": Vector2i(3840, 2160)},
	{"label": "7680 x 4320 (8K)", "size": Vector2i(7680, 4320)},
]

const WAV_BYTES_PER_SECOND := 48000 * 2 * 4

var source: Source = Source.GAME
var source_path := ""
var size := Vector2i(1920, 1080)
var fps := 30
var format_id := "ogv"
var start_time := 0.0
var duration := 5.0
var samples_per_frame := 1
var shutter := 0.5
var settle_frames := 0
var msaa := 2
var run_current_scene := false
var output_dir := "user://recordings"
var name_pattern := "{project}_{date}_{time}"


static func format_by_id(id: String) -> Dictionary:
	for f in FORMATS:
		if f["id"] == id:
			return f
	return FORMATS[0]


func format() -> Dictionary:
	return format_by_id(format_id)


func is_editor_source() -> bool:
	return source == Source.EDITOR_3D or source == Source.EDITOR_2D


## File name without folder and extension, from the pattern: {project}, {date}, {time}, {n}.
func file_stem(project_name: String, n := 1, now := Time.get_datetime_dict_from_system()) -> String:
	var stem := name_pattern
	stem = stem.replace("{project}", project_name.validate_filename().replace(" ", "_"))
	stem = stem.replace("{date}", "%04d-%02d-%02d" % [now["year"], now["month"], now["day"]])
	stem = stem.replace("{time}", "%02d-%02d-%02d" % [now["hour"], now["minute"], now["second"]])
	stem = stem.replace("{n}", "%03d" % n)
	return stem.validate_filename()


## The path handed to the engine. Pictures go into a folder of their own, because there are many.
func output_path(project_name: String, n := 1, now := Time.get_datetime_dict_from_system()) -> String:
	var f := format()
	var stem := file_stem(project_name, n, now)
	var base := output_dir.path_join(stem)
	if f["kind"] == "sequence":
		return base.path_join(stem + "." + f["ext"])
	return base + "." + f["ext"]


func frame_count() -> int:
	return int(round(duration * fps))


func effective_size(source_size := Vector2i(1920, 1080)) -> Vector2i:
	return size if size.x > 0 and size.y > 0 else source_size


## A rough estimate of the file size in bytes (it depends on the content: noise and grain make files larger).
func estimate_bytes(source_size := Vector2i(1920, 1080)) -> int:
	var f := format()
	var s := effective_size(source_size)
	var pixels := float(s.x) * float(s.y)
	var out_fps := mini(fps, 50) if f["id"] == "gif" else fps
	var frames := duration * out_fps
	var total := pixels * float(f["bpp"]) * frames
	if f["kind"] == "sequence":
		total += WAV_BYTES_PER_SECOND * duration
	return int(total)


## True for formats and sizes where the user should see the estimate and agree before it starts.
func needs_size_confirmation(free_bytes := -1, source_size := Vector2i(1920, 1080)) -> bool:
	var est := estimate_bytes(source_size)
	var f := format()
	if f["id"] in ["png", "jpg", "avi", "apng"] and est > 200 * 1024 * 1024:
		return true
	if est > 5 * 1024 * 1024 * 1024:
		return true
	return free_bytes >= 0 and est > free_bytes * 0.5


static func humanize(bytes: int) -> String:
	return String.humanize_size(bytes)


## The command line (without the program) that runs the game offline and records it with the Movie Maker.
## [param scene] is the scene to run (empty: the main scene of the project).
func game_arguments(project_dir: String, movie_path: String, scene := "") -> PackedStringArray:
	var args := PackedStringArray(["--path", project_dir])
	if not scene.is_empty():
		args.append(scene)
	args.append_array(["--write-movie", movie_path, "--fixed-fps", str(fps), "--disable-vsync", "--"])
	match source:
		Source.CAMERA:
			args.append("--record-source=camera:%s" % source_path)
		Source.NODE:
			args.append("--record-source=node:%s" % source_path)
		_:
			args.append("--record-source=game")
	if size.x > 0 and size.y > 0:
		args.append("--record-size=%dx%d" % [size.x, size.y])
	args.append("--record-start=%s" % str(start_time))
	args.append("--record-duration=%s" % str(duration))
	args.append("--record-samples=%d" % samples_per_frame)
	args.append("--record-shutter=%s" % str(shutter))
	args.append("--record-settle=%d" % settle_frames)
	args.append("--record-msaa=%d" % msaa)
	args.append("--record-quit")
	return args


func to_dict() -> Dictionary:
	return {
		"source": source, "source_path": source_path, "size": size, "fps": fps, "format_id": format_id,
		"start_time": start_time, "duration": duration, "samples_per_frame": samples_per_frame, "shutter": shutter,
		"settle_frames": settle_frames, "msaa": msaa, "run_current_scene": run_current_scene,
		"output_dir": output_dir, "name_pattern": name_pattern,
	}


func from_dict(d: Dictionary) -> void:
	for key in d:
		if key in self and typeof(self.get(key)) == typeof(d[key]):
			set(key, d[key])
	_sanitize()


## Keeps values in a range the recorder accepts (saved settings may come from an older version or be edited by hand).
func _sanitize() -> void:
	fps = clampi(fps, 1, 300)
	duration = clampf(duration, 0.01, 36000.0)
	start_time = maxf(start_time, 0.0)
	samples_per_frame = clampi(samples_per_frame, 1, 256)
	shutter = clampf(shutter, 0.01, 1.0)
	settle_frames = clampi(settle_frames, 0, 4096)
	size = Vector2i(clampi(size.x, 0, 16384), clampi(size.y, 0, 16384))
	if not FORMATS.any(func(f): return f["id"] == format_id):
		format_id = FORMATS[0]["id"]
