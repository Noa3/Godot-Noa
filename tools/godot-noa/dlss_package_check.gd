# PC check for the NVIDIA DLSS package (Super Resolution and Ray Reconstruction), run by dlss_package_check.sh.
#
# godot --rendering-driver vulkan --path <project with addons/nvidia_dlss> -s dlss_package_check.gd
# Environment: PHASE=sr (default) or rr, OUT_DIR=<folder for the png files>.
#
# Every check prints one line "CHECK <name> PASS|FAIL <value> (expected <range>)"; the exit code is 1 if one failed.
# sr: a static scene is rendered at native size, with plain bilinear scaling, with FSR 2 and with DLSS (scale 0.5), then DLSS
#     at 0.67, with a moving camera, after a switch DLSS -> FSR 2 -> DLSS, and after a window resize.
# rr: the same scene with path tracing, once with the built-in denoiser at native size and once with DLSS Ray Reconstruction.
extends SceneTree

const STAGE_FRAMES := 45 # temporal upscalers need a few frames to converge
const PT_STAGE_FRAMES := 120

var phase := "sr"
var out_dir := "."
var frame := 0
var stage := -1
var stage_start := 0
var images := {}
var failures := 0
var cam: Camera3D
var env: Environment
var stages: Array = []

func _initialize() -> void:
	if OS.get_environment("PHASE") != "":
		phase = OS.get_environment("PHASE")
	if OS.get_environment("OUT_DIR") != "":
		out_dir = OS.get_environment("OUT_DIR")
	print("registry names=", UpscalerRegistry.get_plugin_names(), " available=", UpscalerRegistry.get_available_plugin_names())
	_check("dlss registered", "dlss" in UpscalerRegistry.get_plugin_names(), "true")
	_check("dlss available on this GPU", UpscalerRegistry.is_plugin_available("dlss"), "true (an NVIDIA RTX GPU with a recent driver)")
	if failures > 0:
		print("The package is missing or does not start (see the lines starting with 'DLSS package:'). Stopping.")
		quit(1)
		return
	_build_scene()
	UpscalerRegistry.set_active_plugin("dlss")
	if phase == "rr":
		if not RenderingServer.is_raytracing_available():
			_check("raytracing available", false, "true (project setting rendering/raytracing/enabled)")
			quit(1)
			return
		RenderingServer.set_raytracing_mode(2) # path tracing
		stages = [
			{"name": "pt_native", "mode": Viewport.SCALING_3D_MODE_BILINEAR, "scale": 1.0, "denoiser": 2, "frames": PT_STAGE_FRAMES},
			{"name": "pt_rr", "mode": Viewport.SCALING_3D_MODE_PLUGIN, "scale": 0.5, "denoiser": 1, "frames": PT_STAGE_FRAMES},
			{"name": "pt_dlss_sr", "mode": Viewport.SCALING_3D_MODE_PLUGIN, "scale": 0.5, "denoiser": 2, "frames": PT_STAGE_FRAMES},
		]
	else:
		stages = [
			{"name": "native", "mode": Viewport.SCALING_3D_MODE_BILINEAR, "scale": 1.0},
			{"name": "bilinear", "mode": Viewport.SCALING_3D_MODE_BILINEAR, "scale": 0.5},
			{"name": "fsr2", "mode": Viewport.SCALING_3D_MODE_FSR2, "scale": 0.5},
			{"name": "dlss", "mode": Viewport.SCALING_3D_MODE_PLUGIN, "scale": 0.5},
			{"name": "dlss_067", "mode": Viewport.SCALING_3D_MODE_PLUGIN, "scale": 0.67},
			{"name": "dlss_motion", "mode": Viewport.SCALING_3D_MODE_PLUGIN, "scale": 0.5, "move": true, "frames": 90},
			{"name": "fsr2_again", "mode": Viewport.SCALING_3D_MODE_FSR2, "scale": 0.5, "frames": 10, "no_capture": true},
			{"name": "dlss_after_switch", "mode": Viewport.SCALING_3D_MODE_PLUGIN, "scale": 0.5},
			{"name": "dlss_resized", "mode": Viewport.SCALING_3D_MODE_PLUGIN, "scale": 0.5, "resize": Vector2i(1280, 720)},
		]

func _build_scene() -> void:
	var checker := Image.create(256, 256, false, Image.FORMAT_RGB8)
	for y in 256:
		for x in 256:
			var on := ((x / 8) + (y / 8)) % 2 == 0
			checker.set_pixel(x, y, Color(0.85, 0.85, 0.85) if on else Color(0.15, 0.15, 0.2))
	checker.generate_mipmaps()
	var tex := ImageTexture.create_from_image(checker)
	var floor_mi := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(40, 40)
	floor_mi.mesh = plane
	var fm := StandardMaterial3D.new()
	fm.albedo_texture = tex
	fm.uv1_scale = Vector3(20, 20, 1)
	floor_mi.material_override = fm
	root.add_child(floor_mi)
	for i in 5:
		var s := MeshInstance3D.new()
		s.mesh = SphereMesh.new() if i % 2 == 0 else BoxMesh.new()
		var m := StandardMaterial3D.new()
		m.albedo_color = Color.from_hsv(float(i) / 5.0, 0.7, 0.9)
		m.roughness = 0.35
		s.material_override = m
		s.position = Vector3(-4 + i * 2.0, 0.5, -1.0 - (i % 2) * 2.0)
		root.add_child(s)
	# A thin fence: one-pixel structures are what a temporal upscaler is for.
	for i in 30:
		var post := MeshInstance3D.new()
		var b := BoxMesh.new()
		b.size = Vector3(0.04, 1.2, 0.04)
		post.mesh = b
		post.position = Vector3(-6 + i * 0.4, 0.6, -6.0)
		root.add_child(post)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-45, 30, 0)
	sun.shadow_enabled = true
	root.add_child(sun)
	env = Environment.new()
	env.background_mode = Environment.BG_SKY
	var sky := Sky.new()
	sky.sky_material = ProceduralSkyMaterial.new()
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	cam = Camera3D.new()
	cam.position = Vector3(0, 2.2, 5.5)
	cam.rotation_degrees = Vector3(-16, 0, 0)
	root.add_child(cam)

func _check(check_name: String, ok: bool, expected: String, value := "") -> void:
	if not ok:
		failures += 1
	print("CHECK ", check_name, " ", "PASS" if ok else "FAIL", " ", value, " (expected ", expected, ")")

func _lum(img: Image) -> float:
	var sum := 0.0
	var n := 0
	for y in range(0, img.get_height(), 3):
		for x in range(0, img.get_width(), 3):
			sum += img.get_pixel(x, y).get_luminance()
			n += 1
	return sum / maxf(n, 1)

func _max_lum(img: Image) -> float:
	var m := 0.0
	for y in range(0, img.get_height(), 3):
		for x in range(0, img.get_width(), 3):
			m = maxf(m, img.get_pixel(x, y).get_luminance())
	return m

# Mean absolute luminance difference over a pixel grid (same size images only).
func _mad(a: Image, b: Image) -> float:
	if a.get_size() != b.get_size():
		return -1.0
	var sum := 0.0
	var n := 0
	for y in range(0, a.get_height(), 2):
		for x in range(0, a.get_width(), 2):
			sum += absf(a.get_pixel(x, y).get_luminance() - b.get_pixel(x, y).get_luminance())
			n += 1
	return sum / maxf(n, 1)

func _process(_delta: float) -> bool:
	frame += 1
	if stage >= 0 and stages[stage].get("move", false):
		cam.position.x = sin(float(frame - stage_start) / 30.0) * 1.5 # fixed step, independent of the frame rate
	if stage < 0 or frame - stage_start >= int(stages[stage].get("frames", STAGE_FRAMES)):
		if stage >= 0:
			_finish_stage()
		stage += 1
		if stage >= stages.size():
			_summary()
			quit(1 if failures > 0 else 0)
			return false
		_begin_stage()
	return false

func _begin_stage() -> void:
	stage_start = frame
	var st: Dictionary = stages[stage]
	print("--- stage ", st["name"], " scale ", st["scale"])
	root.scaling_3d_scale = st["scale"]
	root.scaling_3d_mode = st["mode"]
	if st.has("denoiser"):
		env.pathtracing_denoiser = st["denoiser"]
	if st.has("resize"):
		root.size = st["resize"]
	if not st.get("move", false):
		cam.position.x = 0.0
	if st["mode"] == Viewport.SCALING_3D_MODE_PLUGIN:
		_check(st["name"] + ": active plugin is dlss", UpscalerRegistry.get_active_plugin_name() == "dlss", "dlss", UpscalerRegistry.get_active_plugin_name())

func _finish_stage() -> void:
	var st: Dictionary = stages[stage]
	if st.get("no_capture", false):
		return
	var img := root.get_texture().get_image()
	images[st["name"]] = img
	img.save_png(out_dir + "/" + st["name"] + ".png")
	var lum := _lum(img)
	_check(st["name"] + ": picture is not black", lum > 0.03, "> 0.03", "%.3f" % lum)
	var max_lum := _max_lum(img)
	_check(st["name"] + ": no exploding pixels", max_lum < 50.0 and not is_nan(max_lum), "< 50", "max %.2f" % max_lum)

func _summary() -> void:
	if phase == "sr":
		var native: Image = images["native"]
		var native_lum := _lum(native)
		for n in ["dlss", "dlss_067", "dlss_motion", "dlss_after_switch"]:
			var r := _lum(images[n]) / native_lum
			_check(n + ": brightness vs native", r > 0.9 and r < 1.1, "0.90 .. 1.10", "%.3f" % r)
		var mad_dlss := _mad(images["dlss"], native)
		var mad_bilinear := _mad(images["bilinear"], native)
		var mad_fsr2 := _mad(images["fsr2"], native)
		print("MAD vs native: dlss=%.4f fsr2=%.4f bilinear=%.4f" % [mad_dlss, mad_fsr2, mad_bilinear])
		_check("dlss closer to native than plain bilinear", mad_dlss < mad_bilinear, "dlss < bilinear", "%.4f vs %.4f" % [mad_dlss, mad_bilinear])
		var d := _mad(images["dlss"], images["fsr2"])
		_check("dlss differs from FSR 2 (no silent fallback)", d > 0.002, "> 0.002", "%.4f" % d)
		print("Look at dlss.png, fsr2.png, native.png and dlss_motion.png: thin fence posts at the back, no smear behind moving things.")
	else:
		var ref: Image = images["pt_native"]
		var ref_lum := _lum(ref)
		for n in ["pt_rr", "pt_dlss_sr"]:
			var r := _lum(images[n]) / ref_lum
			_check(n + ": brightness vs built-in denoiser at native size", r > 0.8 and r < 1.2, "0.80 .. 1.20", "%.3f" % r)
		var d := _mad(images["pt_rr"], images["pt_dlss_sr"])
		_check("Ray Reconstruction differs from DLSS Super Resolution with the built-in denoiser", d > 0.0005, "> 0.0005", "%.4f" % d)
		print("Look at pt_native.png, pt_rr.png and pt_dlss_sr.png: pt_rr should be as clean as pt_native or cleaner, with sharp texture and no smear.")
	print("RESULT ", "PASS" if failures == 0 else "FAIL (%d checks)" % failures)
