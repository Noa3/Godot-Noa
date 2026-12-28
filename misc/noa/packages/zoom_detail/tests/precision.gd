extends SceneTree
## How far the plain UV coordinate ("naive") carries, against the anchored one.
##   xvfb-run -a godot --path misc/noa/packages/zoom_detail --resolution 640x360 -s tests/precision.gd -- --out=/tmp/precision
## Renders the same view with zoom_mode 0 (naive) and 1 (anchored) for a surface of 1x and 1000x the size and prints the
## root-mean-square difference of the two pictures (0..255). Where the naive coordinate has run out of digits, the
## pictures differ. Options: --kind=skin|fabric, --f=<pixel sizes>, --scales=<surface scales>, --save=1 keeps the pictures.

var args := {}


func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		var kv := a.trim_prefix("--").split("=", true, 1)
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	_run.call_deferred()


func _rms(a: Image, b: Image) -> float:
	var da := a.get_data()
	var db := b.get_data()
	var sum := 0.0
	var n := 0
	for i in range(0, da.size(), 4):
		for c in 3:
			var d := float(da[i + c]) - float(db[i + c])
			sum += d * d
			n += 1
	return sqrt(sum / n)


func _run() -> void:
	var kind_name: String = args.get("kind", "skin")
	var out: String = args.get("out", "/tmp/precision")
	DirAccess.make_dir_recursive_absolute(out)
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
	var cam := Camera3D.new()
	root.add_child(cam)
	cam.current = true
	var surf := ZoomSurface.new()
	surf.kind = ZoomSurface.Kind.FABRIC if kind_name == "fabric" else ZoomSurface.Kind.SKIN
	surf.mesh = ZoomDemoMeshes.cloth() if kind_name == "fabric" else ZoomDemoMeshes.skin()
	root.add_child(surf)
	var base_uv_scale := 0.4 if kind_name == "fabric" else 0.3
	var H := float(root.size.y)
	print("scale   f(m/px)   rms(naive, anchored)   [0 = identical]")
	for sc_s in String(args.get("scales", "1,1000")).split(","):
		var sc := float(sc_s)
		surf.scale = Vector3.ONE * sc
		surf.uv_scale_m = base_uv_scale * sc
		for fs in String(args.get("f", "1e-5,1e-6,1e-7,3e-8,1e-8,3e-9")).split(","):
			var f := float(fs)
			var plan := ZoomSurface.plan_zoom(f, H, 40.0, 0.05)
			cam.set_perspective(plan.y, plan.x * 0.05, plan.x * 20.0 + 1.0)
			var imgs := []
			for mode in [0, 1]:
				surf.get_zoom_material().set_shader_parameter("zoom_mode", mode)
				surf.frame_focus(cam, 0.5, 0.5, plan.x, 25.0)
				await process_frame
				await process_frame
				await process_frame
				imgs.append(root.get_texture().get_image())
				if args.has("save"):
					imgs[-1].save_png("%s/%s_s%s_f%s_m%d.png" % [out, kind_name, sc_s, fs, mode])
			print("%6s  %8s   %.2f" % [sc_s, fs, _rms(imgs[0], imgs[1])])
	quit()
