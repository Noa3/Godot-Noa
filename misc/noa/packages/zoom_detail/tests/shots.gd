extends SceneTree
## Zoom sequence of stills.
##   xvfb-run -a godot --path misc/noa/packages/zoom_detail --resolution 640x360 -s tests/shots.gd -- \
##       --kind=fabric --f=1e-3,1e-4,1e-5,1e-6,1e-7,1e-8,3e-9 --out=/tmp/zoom
## Options: --kind=fabric|skin, --f=<pixel sizes in meters per pixel, comma separated>, --out=<folder>, --mode=0|1|2
## (naive, anchored, auto), --tilt=<degrees>, --u= --v= (focus UV), --min-distance=, --mask=<band bits>, --amount=, --param=name=value,name=value (shader parameters), --strands=<budget> (loose fibre geometry, fabric), --no-sss (skin without screen-space scattering)

var args := {}


func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		var kv := a.trim_prefix("--").split("=", true, 1)
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	_run.call_deferred()


func _run() -> void:
	var kind_name: String = args.get("kind", "fabric")
	var out: String = args.get("out", "/tmp/zoom")
	DirAccess.make_dir_recursive_absolute(out)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.05, 0.05, 0.06)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.55, 0.6, 0.7)
	env.ambient_light_energy = 0.5
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR if int(args.get("debug", "0")) != 0 else Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	var light := DirectionalLight3D.new()
	light.rotation_degrees = Vector3(-35, 40, 0)
	light.light_energy = 2.2
	root.add_child(light)
	var cam := Camera3D.new()
	root.add_child(cam)
	cam.current = true
	cam.position = Vector3(float(args.get("cam-x", "0")), 0, 0)
	var surf := ZoomSurface.new()
	surf.kind = ZoomSurface.Kind.FABRIC if kind_name == "fabric" else ZoomSurface.Kind.SKIN
	if kind_name == "fabric":
		surf.mesh = ZoomDemoMeshes.cloth()
		surf.uv_scale_m = 0.4
	else:
		surf.mesh = ZoomDemoMeshes.skin()
		surf.uv_scale_m = 0.3
	if args.has("no-sss"):
		surf.screen_space_scattering = false
	root.add_child(surf)
	surf.get_zoom_material().set_shader_parameter("zoom_mode", int(args.get("mode", "2")))
	surf.get_zoom_material().set_shader_parameter("zoom_band_mask", int(args.get("mask", "255")))
	if args.has("sss"):
		surf.get_zoom_material().set_shader_parameter("sss_strength", float(args["sss"]))
	surf.get_zoom_material().set_shader_parameter("zoom_debug", int(args.get("debug", "0")))
	surf.get_zoom_material().set_shader_parameter("zoom_amount", float(args.get("amount", "1.0")))
	for pair in String(args.get("param", "")).split(","):
		var kv2 := pair.split("=")
		if kv2.size() == 2:
			surf.get_zoom_material().set_shader_parameter(kv2[0], float(kv2[1]))
	if args.has("strands"):
		var strands := ZoomStrands.new()
		strands.enabled = true
		strands.max_strands = int(args["strands"]) if int(args["strands"]) > 1 else 1500
		surf.add_child(strands)
	if args.has("scale"):
		surf.scale = Vector3.ONE * float(args["scale"])
		surf.uv_scale_m *= float(args["scale"])
	var u := float(args.get("u", "0.5037"))
	var v := float(args.get("v", "0.5021"))
	var tilt := float(args.get("tilt", "25"))
	var min_distance := float(args.get("min-distance", "0.05"))
	var H := float(root.size.y)
	for fs in String(args.get("f", "1e-3")).split(","):
		var f := float(fs)
		var plan := ZoomSurface.plan_zoom(f, H, 40.0, min_distance)
		cam.set_perspective(plan.y, plan.x * float(args.get("near-factor", "0.05")), plan.x * 20.0 + 1.0)
		surf.frame_focus(cam, u, v, plan.x, tilt)
		await process_frame
		await process_frame
		await process_frame
		var img := root.get_texture().get_image()
		var path := "%s/%s_f%s.png" % [out, kind_name, fs]
		img.save_png(path)
		print("shot ", path, " d=", plan.x, " fov=", plan.y, " focus=", surf.has_focus)
	quit()
