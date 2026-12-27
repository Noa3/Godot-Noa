extends SceneTree
## Zoom video: an even zoom (constant speed on a log scale, a little ease in and out) from a view 1 m wide down to a
## pixel size of 1 micrometer, with the strand geometry on and a scale bar. One PNG per frame, written only after the
## shaders and the strands for that frame are ready; then ffmpeg (if found) makes the MP4.
##
##   godot --path misc/noa/packages/zoom_detail --resolution 1920x1080 -s tests/video.gd -- --out=/tmp/zoom_video
##
## Options: --kind=fabric|skin, --seconds=14, --fps=60, --width-start=1.0 (meters across the first frame),
## --pixel-end=1e-6 (meters per pixel in the last frame), --tilt=20, --u= --v= (focus), --no-strands, --no-encode,
## --start-frame=N --end-frame=M (render a part, for example to continue), --warmup=30 (frames before the first one),
## --ease=0.5 (0 = constant speed, 1 = full smoothstep).

var args := {}
var surf: ZoomSurface
var cam: Camera3D
var strands: ZoomStrands
var bar: ColorRect
var label: Label


func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		var kv := a.trim_prefix("--").split("=", true, 1)
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	_run.call_deferred()


func _run() -> void:
	var kind_name: String = args.get("kind", "fabric")
	var out: String = args.get("out", "/tmp/zoom_video")
	var fps := int(args.get("fps", "60"))
	var seconds := float(args.get("seconds", "14"))
	var frames := int(round(fps * seconds))
	var H := float(root.size.y)
	var W := float(root.size.x)
	var f0 := float(args.get("width-start", "1.0")) / W
	var f1 := float(args.get("pixel-end", "1e-6"))
	var ease_amount := float(args.get("ease", "0.5"))
	var tilt := float(args.get("tilt", "20"))
	var u := float(args.get("u", "0.5037"))
	var v := float(args.get("v", "0.5021"))
	var first := int(args.get("start-frame", "0"))
	var last := mini(int(args.get("end-frame", str(frames - 1))), frames - 1)
	DirAccess.make_dir_recursive_absolute(out)
	_build_scene(kind_name)
	# Warm-up: draw the first frame a number of times so that every pipeline is compiled before anything is saved.
	var warm := int(args.get("warmup", "30"))
	_set_frame(f0, u, v, tilt, W, H)
	for i in warm:
		await process_frame
	for i in range(first, last + 1):
		var t := float(i) / float(maxi(frames - 1, 1))
		var s := lerpf(t, t * t * (3.0 - 2.0 * t), ease_amount)
		var f := exp(lerpf(log(f0), log(f1), s))
		_set_frame(f, u, v, tilt, W, H)
		await _wait_ready(f)
		var img := root.get_texture().get_image()
		var path := "%s/frame_%05d.png" % [out, i]
		img.save_png(path)
		if i % 30 == 0 or i == last:
			print("frame %d/%d  pixel %s m  strands %d  -> %s" % [i, frames - 1, String.num_scientific(f), strands.get_strand_count() if strands else 0, path])
	if not args.has("no-encode") and first == 0 and last == frames - 1:
		_encode(out, fps)
	quit()


func _build_scene(kind_name: String) -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.05, 0.05, 0.06)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.55, 0.6, 0.7)
	env.ambient_light_energy = 0.5
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	var light := DirectionalLight3D.new()
	light.rotation_degrees = Vector3(-35, 40, 0)
	light.light_energy = 2.2
	root.add_child(light)
	cam = Camera3D.new()
	root.add_child(cam)
	cam.current = true
	surf = ZoomSurface.new()
	surf.kind = ZoomSurface.Kind.FABRIC if kind_name == "fabric" else ZoomSurface.Kind.SKIN
	if kind_name == "fabric":
		surf.mesh = ZoomDemoMeshes.cloth()
		surf.uv_scale_m = 0.4
	else:
		surf.mesh = ZoomDemoMeshes.skin()
		surf.uv_scale_m = 0.3
	root.add_child(surf)
	if kind_name == "fabric" and not args.has("no-strands"):
		strands = ZoomStrands.new()
		strands.enabled = true
		surf.add_child(strands)
	# Scale bar and the width of the view, drawn on top.
	var layer := CanvasLayer.new()
	root.add_child(layer)
	bar = ColorRect.new()
	bar.color = Color(1, 1, 1, 0.9)
	layer.add_child(bar)
	label = Label.new()
	label.add_theme_font_size_override("font_size", int(root.size.y / 40.0))
	label.add_theme_color_override("font_color", Color(1, 1, 1, 0.95))
	label.add_theme_color_override("font_outline_color", Color(0, 0, 0, 0.8))
	label.add_theme_constant_override("outline_size", 4)
	layer.add_child(label)


func _set_frame(f: float, u: float, v: float, tilt: float, W: float, H: float) -> void:
	var plan := ZoomSurface.plan_zoom(f, H, 40.0, 0.05)
	cam.set_perspective(plan.y, plan.x * 0.05, plan.x * 20.0 + 1.0)
	surf.frame_focus(cam, u, v, plan.x, tilt)
	# Scale bar: a round length (1, 2 or 5 times a power of ten) that takes about a fifth of the width.
	var width_m := f * W
	var target := width_m * 0.2
	var mag := pow(10.0, floor(log(target) / log(10.0)))
	var nice := mag
	for m in [1.0, 2.0, 5.0, 10.0]:
		if m * mag <= target:
			nice = m * mag
	var bar_px := nice / f
	var margin := H / 24.0
	bar.size = Vector2(bar_px, maxf(3.0, H / 270.0))
	bar.position = Vector2(margin, H - margin - bar.size.y)
	label.text = "%s     view width %s" % [_length_text(nice), _length_text(width_m)]
	label.position = Vector2(margin, H - margin - bar.size.y - H / 28.0)


static func _length_text(m: float) -> String:
	if m >= 1.0:
		return "%s m" % String.num(m, 2)
	if m >= 1.0e-3:
		return "%s mm" % String.num(m * 1.0e3, 2)
	if m >= 1.0e-6:
		return "%s µm" % String.num(m * 1.0e6, 2)
	return "%s nm" % String.num(m * 1.0e9, 1)


# A frame is saved only after the surface has the new focus, the strands are built for it and two more frames were drawn.
func _wait_ready(f: float) -> void:
	await process_frame
	await process_frame
	var tries := 0
	while strands != null and f < strands.max_pixel_size * 0.9 and strands.get_strand_count() == 0 and tries < 20:
		await process_frame
		tries += 1
	await process_frame


func _encode(out: String, fps: int) -> void:
	var mp4 := out.path_join("zoom_video.mp4")
	var exit := OS.execute("ffmpeg", ["-y", "-framerate", str(fps), "-i", out.path_join("frame_%05d.png"),
			"-c:v", "libx264", "-preset", "slow", "-crf", "14", "-pix_fmt", "yuv420p", mp4], [], true)
	if exit == 0:
		print("video: ", mp4)
	else:
		print("ffmpeg did not run (exit %d). Encode by hand:\n  ffmpeg -y -framerate %d -i %s/frame_%%05d.png -c:v libx264 -preset slow -crf 14 -pix_fmt yuv420p %s" % [exit, fps, out, mp4])
