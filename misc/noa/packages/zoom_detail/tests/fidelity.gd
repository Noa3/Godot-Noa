extends SceneTree
## Does the fade hide what a pixel cannot show? Two measures, for the zoom material with and without the fade
## (zoom_no_fade) and with the detail off (zoom_amount 0):
##  * error: RMS difference (0..255) between the normal picture and the same view rendered at 3x the resolution and
##    averaged down (what an ideal filter would give);
##  * shimmer: RMS difference between two pictures taken with the camera moved by a quarter of a pixel (the detail
##    should move smoothly, not flicker).
##   xvfb-run -a godot --path misc/noa/packages/zoom_detail --resolution 640x360 -s tests/fidelity.gd -- --kind=fabric
## Options: --kind=fabric|skin, --f=<pixel sizes>.

var args := {}
const SS := 3


func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		var kv := a.trim_prefix("--").split("=", true, 1)
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	_run.call_deferred()


func _luma(img: Image) -> PackedFloat32Array:
	img.convert(Image.FORMAT_RGBA8)
	var d := img.get_data()
	var out := PackedFloat32Array()
	out.resize(img.get_width() * img.get_height())
	for i in out.size():
		out[i] = 0.2126 * d[i * 4] + 0.7152 * d[i * 4 + 1] + 0.0722 * d[i * 4 + 2]
	return out


func _down(luma: PackedFloat32Array, w: int, h: int) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	out.resize(w * h)
	for y in h:
		for x in w:
			var s := 0.0
			for j in SS:
				for i in SS:
					s += luma[(y * SS + j) * w * SS + x * SS + i]
			out[y * w + x] = s / (SS * SS)
	return out


func _rms(a: PackedFloat32Array, b: PackedFloat32Array) -> float:
	var s := 0.0
	for i in a.size():
		var d := a[i] - b[i]
		s += d * d
	return sqrt(s / a.size())


func _shot(vp: SubViewport) -> Image:
	RenderingServer.force_draw(false)
	return vp.get_texture().get_image()


func _run() -> void:
	var kind_name: String = args.get("kind", "fabric")
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.55, 0.6, 0.7)
	env.ambient_light_energy = 0.5
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	var light := DirectionalLight3D.new()
	light.rotation_degrees = Vector3(-35, 40, 0)
	root.add_child(light)
	var surf := ZoomSurface.new()
	surf.kind = ZoomSurface.Kind.FABRIC if kind_name == "fabric" else ZoomSurface.Kind.SKIN
	surf.mesh = ZoomDemoMeshes.cloth() if kind_name == "fabric" else ZoomDemoMeshes.skin()
	surf.uv_scale_m = 0.4 if kind_name == "fabric" else 0.3
	surf.auto_update = false
	root.add_child(surf)
	var mat := surf.get_zoom_material()
	mat.set_shader_parameter("sss_strength", 0.0)
	var W := 640
	var Hh := 360
	var lo := SubViewport.new()
	lo.size = Vector2i(W, Hh)
	lo.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	root.add_child(lo)
	var hi := SubViewport.new()
	hi.size = Vector2i(W * SS, Hh * SS)
	hi.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	root.add_child(hi)
	var cam_lo := Camera3D.new()
	lo.add_child(cam_lo)
	var cam_hi := Camera3D.new()
	hi.add_child(cam_hi)
	print("f(m/px)   error: fade  no_fade  flat   |  shimmer: fade  no_fade  flat")
	for fs in String(args.get("f", "1e-3,5e-4,2e-4,1e-4,3e-5,1e-5,3e-6,1e-6")).split(","):
		var f := float(fs)
		var plan := ZoomSurface.plan_zoom(f, float(Hh), 40.0, 0.05)
		for cam in [cam_lo, cam_hi]:
			cam.set_perspective(plan.y, plan.x * 0.05, plan.x * 20.0 + 1.0)
			cam.transform = Transform3D.IDENTITY
		cam_lo.current = true
		cam_hi.current = true
		surf.frame_focus(cam_lo, 0.5, 0.5, plan.x, 25.0)
		# The reference: the normal material, same view, 3x the pixels, averaged down. At 3x the pixels the fade lets
		# in three times finer detail, so this is close to what an ideal filter of the full detail gives.
		mat.set_shader_parameter("zoom_no_fade", false)
		mat.set_shader_parameter("zoom_amount", 1.0)
		surf.update_from_camera(cam_hi)
		await process_frame
		var ref := _down(_luma(_shot(hi)), W, Hh)
		var results := {}
		for variant in ["fade", "no_fade", "flat"]:
			mat.set_shader_parameter("zoom_no_fade", variant == "no_fade")
			mat.set_shader_parameter("zoom_amount", 0.0 if variant == "flat" else 1.0)
			surf.update_from_camera(cam_lo)
			await process_frame
			var img_a := _luma(_shot(lo))
			# move the camera by a quarter of a pixel along x
			var shift := 0.25 * f
			cam_lo.position = Vector3(shift, 0, 0)
			surf.update_from_camera(cam_lo)
			await process_frame
			var img_b := _luma(_shot(lo))
			cam_lo.position = Vector3.ZERO
			results[variant] = [_rms(img_a, ref), _rms(img_a, img_b)]
		print("%-8s  %6.2f  %6.2f  %6.2f   |   %6.2f  %6.2f  %6.2f" % [fs,
			results["fade"][0], results["no_fade"][0], results["flat"][0],
			results["fade"][1], results["no_fade"][1], results["flat"][1]])
	quit()
