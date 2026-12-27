extends SceneTree
## Cost of the bands: time of one frame with the zoom material, per pixel size and per band.
##   xvfb-run -a godot --path misc/noa/packages/zoom_detail --resolution 640x360 -s tests/cost.gd -- --kind=skin
## On a machine without a GPU (lavapipe) the numbers are CPU time of the software rasteriser, so only the *differences*
## between lines say something (the pixel count is the same in every line). On a real GPU use --frames=200 and a larger
## --resolution, and compare the same lines. Options: --kind=fabric|skin, --f=<pixel sizes>, --frames=<n>, --strands[=<budget>] (fabric: also the cost of ZoomStrands), --variants (skin: what the base shader costs without SSS, clearcoat, backlight).
##
## Columns: standard = StandardMaterial3D, flat = zoom shader with zoom_amount 0, context = shader with all bands masked off
## (only the cheap coordinate and frame code runs), full = all bands, then each band alone minus context.

var args := {}
var surf: ZoomSurface
var cam: Camera3D


func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		var kv := a.trim_prefix("--").split("=", true, 1)
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	_run.call_deferred()


func _frame_ms(frames: int) -> float:
	var times := []
	for i in 3:
		RenderingServer.force_draw(false)
	for i in frames:
		var t := Time.get_ticks_usec()
		RenderingServer.force_draw(false)
		times.append(Time.get_ticks_usec() - t)
	times.sort()
	return float(times[times.size() / 2]) / 1000.0


# Skin only: the same frame with parts of the base shader removed, to find out what the material costs before any band
# runs. Each variant is the zoom shader with zoom_amount 0 (no bands) and some statements cut out of its text.
func _variant_ms(frames: int, drop: Array) -> float:
	var code := (surf.get_zoom_material().shader as Shader).code
	code = code.replace("#include \"zoom_common.gdshaderinc\"", "#include \"res://addons/zoom_detail/shaders/zoom_common.gdshaderinc\"")
	var kept := PackedStringArray()
	for line in code.split("\n"):
		var cut := false
		for word in drop:
			if String(line).contains(word) and not String(line).strip_edges().begins_with("//"):
				cut = true
		if not cut:
			kept.append(line)
	var shader := Shader.new()
	shader.code = "\n".join(kept)
	var mat := ShaderMaterial.new()
	mat.shader = shader
	mat.set_shader_parameter("zoom_amount", 0.0)
	surf.material_override = mat
	return _frame_ms(frames)


func _run() -> void:
	var kind_name: String = args.get("kind", "skin")
	var frames := int(args.get("frames", "15"))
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
	cam = Camera3D.new()
	root.add_child(cam)
	cam.current = true
	surf = ZoomSurface.new()
	surf.kind = ZoomSurface.Kind.FABRIC if kind_name == "fabric" else ZoomSurface.Kind.SKIN
	surf.mesh = ZoomDemoMeshes.cloth() if kind_name == "fabric" else ZoomDemoMeshes.skin()
	surf.uv_scale_m = 0.4 if kind_name == "fabric" else 0.3
	root.add_child(surf)
	var bands := 5
	var std := StandardMaterial3D.new()
	var zoom_mat := surf.get_zoom_material()
	var H := float(root.size.y)
	var header := "f(m/px)   standard   flat    context   full  |"
	for b in bands:
		header += "  band%d" % b
	if args.has("strands") and kind_name == "fabric":
		header += "  strands"
	print(header)
	for fs in String(args.get("f", "1e-3,1e-4,1e-5,1e-6,1e-7,1e-8")).split(","):
		var f := float(fs)
		var plan := ZoomSurface.plan_zoom(f, H, 40.0, 0.05)
		cam.set_perspective(plan.y, plan.x * 0.05, plan.x * 20.0 + 1.0)
		surf.frame_focus(cam, 0.5, 0.5, plan.x, 25.0)
		surf.update_from_camera(cam)
		surf.auto_update = false
		await process_frame
		surf.material_override = std
		var t_std := _frame_ms(frames)
		surf.material_override = zoom_mat
		zoom_mat.set_shader_parameter("zoom_amount", 0.0)
		var t_flat := _frame_ms(frames)
		zoom_mat.set_shader_parameter("zoom_amount", 1.0)
		zoom_mat.set_shader_parameter("zoom_band_mask", 0)
		var t_ctx := _frame_ms(frames)
		zoom_mat.set_shader_parameter("zoom_band_mask", 255)
		var t_full := _frame_ms(frames)
		var line := "%-8s  %7.1f  %7.1f  %7.1f  %7.1f  |" % [fs, t_std, t_flat, t_ctx, t_full]
		for b in bands:
			zoom_mat.set_shader_parameter("zoom_band_mask", 1 << b)
			line += " %+6.1f" % (_frame_ms(frames) - t_ctx)
		zoom_mat.set_shader_parameter("zoom_band_mask", 255)
		if args.has("variants") and kind_name == "skin":
			var base := _variant_ms(frames, [])
			var no_sss := _variant_ms(frames, ["SSS_STRENGTH"])
			var no_coat := _variant_ms(frames, ["CLEARCOAT"])
			var no_back := _variant_ms(frames, ["BACKLIGHT"])
			var none := _variant_ms(frames, ["SSS_STRENGTH", "CLEARCOAT", "BACKLIGHT"])
			line += "\n          base shader without bands: %.2f ms (standard %.2f) | without SSS %+.2f | without clearcoat %+.2f | without backlight %+.2f | without all three %+.2f" % [base, t_std, no_sss - base, no_coat - base, no_back - base, none - base]
			surf.material_override = zoom_mat
		if args.has("strands") and kind_name == "fabric":
			# the strand geometry (ZoomStrands, off by default): full frame with it minus the same without it
			var node := ZoomStrands.new()
			node.enabled = true
			node.max_strands = int(args["strands"]) if int(args["strands"]) > 1 else 1500
			surf.add_child(node)
			for i in 4:
				await process_frame
			var t_with := _frame_ms(frames)
			line += "  %+6.1f (%d fibres)" % [t_with - t_full, node.get_strand_count()]
			node.queue_free()
			await process_frame
		print(line)
	quit()
