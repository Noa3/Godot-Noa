# PC check for the NVIDIA DLSS package (Super Resolution and Ray Reconstruction), run by dlss_package_check.sh.
#
# godot --rendering-driver vulkan --path <project with addons/nvidia_dlss> -s dlss_package_check.gd
# Environment: PHASE=sr (default), presets, rr or rrvariants; OUT_DIR=<folder for the png files>.
#
# Every check prints one line "CHECK <name> PASS|FAIL <value> (expected <range>)"; the exit code is 1 if one failed.
# Lines starting with "INFO" are diagnostics and never fail the run.
# sr:      1080p output, static test scene. Native, bilinear 0.5 and FSR 2 0.5 as references, then DLSS at the scales 0.33,
#          0.5, 0.58, 0.67, 0.77 and 1.0 (all NGX quality modes), a moving camera, DLSS -> FSR 2 -> DLSS, and a window resize.
# presets: DLSS Super Resolution at 0.5 and 0.33 with every model preset (default, J, K, L, M): which ones give a picture.
# rr:      the same scene with path tracing: built-in denoiser at native size, DLSS Super Resolution with the built-in
#          denoiser, then Ray Reconstruction (switched on for this test) at 0.5, 0.67 and 1.0, and at 0.67 with every Ray
#          Reconstruction preset. Also writes every input of the upscaler as a picture, with its value ranges in the log
#          ("UPSCALER DUMP ..."): during Super Resolution and during Ray Reconstruction, and the output of DLSS one frame later.
# rrvariants: Ray Reconstruction at 0.67 with one debugging switch of the package at a time (setting
#          rendering/scaling_3d/dlss/rr_debug, see the package README): which ones give a picture, and what DLSS wrote
#          (UPSCALER DUMP <id> output ... verdict).
extends SceneTree

const STAGE_FRAMES := 45 # temporal upscalers need a few frames to converge
const PT_STAGE_FRAMES := 120
const SETTING_PRESET := "rendering/scaling_3d/dlss/render_preset"
const SETTING_RR_PRESET := "rendering/scaling_3d/dlss/rr_render_preset"
const SETTING_RR_DEBUG := "rendering/scaling_3d/dlss/rr_debug"
# Name -> value of rr_debug.
const RR_VARIANTS := [
	["base", ""], # the package's default: matrices as NVIDIA's own Godot integration hands them over
	["no_matrices", "no_matrices"],
	["matrices_transposed", "matrices_t"],
	["matrices_gpu", "matrices_gpu"],
	["no_specular_mv", "no_spec_mv"],
	["no_matrices_no_specular_mv", "no_matrices,no_spec_mv"],
	["no_hdr_flag", "no_hdr"],
	["depth_not_inverted", "depth_inverted=0"],
	["mv_not_low_res", "no_mv_low_res"],
	["frame_time_16ms", "frame_time=16.7"],
	["reset_every_frame", "reset"],
	["jitter_negated", "jitter_neg"],
	["pre_exposure_2", "pre_exposure=2"],
	["combination", "frame_time=16.7,reset"],
]

var phase := "sr"
var out_dir := "."
var frame := 0
var stage := -1
var stage_start := 0
var images := {}
var lums := {}
var failures := 0
var cam: Camera3D
var env: Environment
var stages: Array = []

func _initialize() -> void:
	if OS.get_environment("PHASE") != "":
		phase = OS.get_environment("PHASE")
	if OS.get_environment("OUT_DIR") != "":
		out_dir = OS.get_environment("OUT_DIR")
	print("registry names=", UpscalerRegistry.get_plugin_names(), " available=", UpscalerRegistry.get_available_plugin_names(), " gpu=", RenderingServer.get_video_adapter_name(), " driver=", RenderingServer.get_video_adapter_api_version(), " window=", root.size)
	_check("dlss registered", "dlss" in UpscalerRegistry.get_plugin_names(), "true")
	_check("dlss available on this GPU", UpscalerRegistry.is_plugin_available("dlss"), "true (an NVIDIA RTX GPU with a recent driver)")
	if failures > 0:
		print("The package is missing or does not start (see the lines starting with 'DLSS package:' and 'NGX:'). Stopping.")
		quit(1)
		return
	_build_scene()
	UpscalerRegistry.set_active_plugin("dlss")
	var plugin := Viewport.SCALING_3D_MODE_PLUGIN
	var bilinear := Viewport.SCALING_3D_MODE_BILINEAR
	var fsr2 := Viewport.SCALING_3D_MODE_FSR2
	if phase == "rr" or phase == "rrvariants":
		if not RenderingServer.is_raytracing_available():
			_check("raytracing available", false, "true (project setting rendering/raytracing/enabled)")
			quit(1)
			return
		RenderingServer.set_raytracing_mode(2) # path tracing
		if phase == "rrvariants":
			stages = [{"name": "pt_native", "mode": bilinear, "scale": 1.0, "denoiser": 2, "frames": 60}]
			var id := 100
			for v in RR_VARIANTS:
				stages.append({"name": "pt_rrv_" + v[0], "mode": plugin, "scale": 0.67, "denoiser": 1, "frames": 60, "dump": id, "rr_debug": v[1], "info": true, "variant": true})
				id += 1
		else:
			stages = [
				{"name": "pt_native", "mode": bilinear, "scale": 1.0, "denoiser": 2, "frames": PT_STAGE_FRAMES},
				{"name": "pt_dlss_sr_067", "mode": plugin, "scale": 0.67, "denoiser": 2, "frames": PT_STAGE_FRAMES, "dump": 1},
				{"name": "pt_rr_067", "mode": plugin, "scale": 0.67, "denoiser": 1, "frames": PT_STAGE_FRAMES, "dump": 2},
				{"name": "pt_rr_050", "mode": plugin, "scale": 0.5, "denoiser": 1, "frames": PT_STAGE_FRAMES},
				{"name": "pt_rr_100", "mode": plugin, "scale": 1.0, "denoiser": 1, "frames": PT_STAGE_FRAMES},
			]
			for p in ["default", "D", "E", "F"]:
				stages.append({"name": "pt_rr_067_preset_" + p, "mode": plugin, "scale": 0.67, "denoiser": 1, "frames": PT_STAGE_FRAMES, "rr_preset": p, "info": true})
	elif phase == "presets":
		stages = [{"name": "native", "mode": bilinear, "scale": 1.0}]
		for scale in [0.5, 0.33]:
			for p in ["default", "J", "K", "L", "M"]:
				stages.append({"name": "sr_preset_%s_%03d" % [p, int(scale * 100)], "mode": plugin, "scale": scale, "sr_preset": p, "info": true})
	else:
		stages = [
			{"name": "native", "mode": bilinear, "scale": 1.0},
			{"name": "bilinear_050", "mode": bilinear, "scale": 0.5},
			{"name": "fsr2_050", "mode": fsr2, "scale": 0.5},
		]
		for scale in [0.33, 0.5, 0.58, 0.67, 0.77, 1.0]:
			stages.append({"name": "dlss_%03d" % int(scale * 100), "mode": plugin, "scale": scale, "compare": true})
		stages.append_array([
			{"name": "dlss_motion", "mode": plugin, "scale": 0.5, "move": true, "frames": 90, "compare": true},
			{"name": "fsr2_again", "mode": fsr2, "scale": 0.5, "frames": 10, "no_capture": true},
			{"name": "dlss_after_switch", "mode": plugin, "scale": 0.67, "compare": true},
			{"name": "dlss_resized", "mode": plugin, "scale": 0.5, "resize": Vector2i(1280, 720)},
		])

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

func _check(check_name: String, ok: bool, expected: String, value := "", info := false) -> void:
	if info:
		print("INFO ", check_name, " ", "OK" if ok else "NOT OK", " ", value)
		return
	if not ok:
		failures += 1
	print("CHECK ", check_name, " ", "PASS" if ok else "FAIL", " ", value, " (expected ", expected, ")")

func _lum(img: Image) -> float:
	var sum := 0.0
	var n := 0
	for y in range(0, img.get_height(), 4):
		for x in range(0, img.get_width(), 4):
			sum += img.get_pixel(x, y).get_luminance()
			n += 1
	return sum / maxf(n, 1)

func _max_lum(img: Image) -> float:
	var m := 0.0
	for y in range(0, img.get_height(), 4):
		for x in range(0, img.get_width(), 4):
			m = maxf(m, img.get_pixel(x, y).get_luminance())
	return m

# Mean absolute luminance difference over a pixel grid (same size images only).
func _mad(a: Image, b: Image) -> float:
	if a.get_size() != b.get_size():
		return -1.0
	var sum := 0.0
	var n := 0
	for y in range(0, a.get_height(), 3):
		for x in range(0, a.get_width(), 3):
			sum += absf(a.get_pixel(x, y).get_luminance() - b.get_pixel(x, y).get_luminance())
			n += 1
	return sum / maxf(n, 1)

func _process(_delta: float) -> bool:
	if stages.is_empty():
		return false # stopped in _initialize
	frame += 1
	if stage >= 0 and stages[stage].get("move", false):
		cam.position.x = sin(float(frame - stage_start) / 30.0) * 1.5 # fixed step, independent of the frame rate
	if stage >= 0 and stages[stage].has("dump") and frame - stage_start == int(stages[stage].get("frames", PT_STAGE_FRAMES)) - 10:
		# Ten frames before the end: the picture has settled. A new number asks the engine to write the inputs of the next frame.
		ProjectSettings.set_setting("rendering/scaling_3d/debug/dump_plugin_inputs_path", out_dir)
		ProjectSettings.set_setting("rendering/scaling_3d/debug/dump_plugin_inputs", int(stages[stage]["dump"]))
	if stage < 0 or frame - stage_start >= int(stages[stage].get("frames", PT_STAGE_FRAMES if phase.begins_with("rr") else STAGE_FRAMES)):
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
	print("--- stage ", st["name"], " scale ", st["scale"], (" rr_debug '" + st["rr_debug"] + "' dump id " + str(st["dump"])) if st.has("rr_debug") else "")
	# The model presets are read when DLSS creates its feature; a changed setting makes it create a new one.
	if st.has("sr_preset"):
		ProjectSettings.set_setting(SETTING_PRESET, st["sr_preset"])
	else:
		ProjectSettings.set_setting(SETTING_PRESET, null) # the package default
	if st.has("rr_preset"):
		ProjectSettings.set_setting(SETTING_RR_PRESET, st["rr_preset"])
	else:
		ProjectSettings.set_setting(SETTING_RR_PRESET, null)
	if st.has("rr_debug"):
		ProjectSettings.set_setting(SETTING_RR_DEBUG, st["rr_debug"])
	else:
		ProjectSettings.set_setting(SETTING_RR_DEBUG, null)
	root.scaling_3d_scale = st["scale"]
	root.scaling_3d_mode = st["mode"]
	if st.has("denoiser"):
		env.pathtracing_denoiser = st["denoiser"]
	if st.has("resize"):
		root.size = st["resize"]
	if not st.get("move", false):
		cam.position.x = 0.0
	if st["mode"] == Viewport.SCALING_3D_MODE_PLUGIN:
		_check(st["name"] + ": active plugin is dlss", UpscalerRegistry.get_active_plugin_name() == "dlss", "dlss", UpscalerRegistry.get_active_plugin_name(), st.get("info", false))

func _finish_stage() -> void:
	var st: Dictionary = stages[stage]
	if st.get("no_capture", false):
		return
	var img := root.get_texture().get_image()
	images[st["name"]] = img
	img.save_png(out_dir + "/" + st["name"] + ".png")
	var lum := _lum(img)
	lums[st["name"]] = lum
	var info: bool = st.get("info", false)
	_check(st["name"] + ": picture is not black", lum > 0.03, "> 0.03", "%.3f" % lum, info)
	var max_lum := _max_lum(img)
	_check(st["name"] + ": no exploding pixels", max_lum < 50.0 and not is_nan(max_lum), "< 50", "max %.2f" % max_lum, info)

func _summary() -> void:
	if phase == "sr":
		var native: Image = images["native"]
		var native_lum: float = lums["native"]
		for st in stages:
			if st.get("compare", false):
				var r: float = lums[st["name"]] / native_lum
				_check(st["name"] + ": brightness vs native", r > 0.9 and r < 1.1, "0.90 .. 1.10", "%.3f" % r)
		var mad_dlss := _mad(images["dlss_050"], native)
		var mad_bilinear := _mad(images["bilinear_050"], native)
		print("MAD vs native: bilinear_050=%.4f fsr2_050=%.4f dlss_050=%.4f" % [mad_bilinear, _mad(images["fsr2_050"], native), mad_dlss])
		_check("dlss_050 closer to native than plain bilinear", mad_dlss < mad_bilinear, "dlss < bilinear", "%.4f vs %.4f" % [mad_dlss, mad_bilinear])
		var d := _mad(images["dlss_050"], images["fsr2_050"])
		_check("dlss_050 differs from FSR 2 (no silent fallback)", d > 0.002, "> 0.002", "%.4f" % d)
		print("Look at dlss_050.png, fsr2_050.png, native.png and dlss_motion.png: thin fence posts at the back, no smear behind moving things.")
	elif phase == "presets":
		var working: Array = []
		var broken: Array = []
		for st in stages:
			if st.has("sr_preset"):
				(working if lums[st["name"]] > 0.03 else broken).append(st["name"])
		print("INFO presets that give a picture: ", working)
		print("INFO presets that give a black picture: ", broken)
		_check("the shipped default preset (K) gives a picture at 0.5 and 0.33", "sr_preset_K_050" in working and "sr_preset_K_033" in working, "both", "working=%s" % [working])
	elif phase == "rrvariants":
		var working: Array = []
		var broken: Array = []
		for st in stages:
			if st.get("variant", false):
				(working if lums[st["name"]] > 0.03 else broken).append(st["name"])
		print("INFO Ray Reconstruction variants that give a picture: ", working)
		print("INFO Ray Reconstruction variants that give a black picture: ", broken)
		print("The output of DLSS for variant N is <N>_output.png (the dump id is in the stage line); its verdict is in the log: grep 'UPSCALER DUMP .* verdict'.")
	else:
		var ref_lum: float = lums["pt_native"]
		for n in ["pt_dlss_sr_067", "pt_rr_067", "pt_rr_050", "pt_rr_100"]:
			var r: float = lums[n] / ref_lum
			_check(n + ": brightness vs built-in denoiser at native size", r > 0.8 and r < 1.2, "0.80 .. 1.20", "%.3f" % r)
		var d := _mad(images["pt_rr_067"], images["pt_dlss_sr_067"])
		_check("Ray Reconstruction differs from DLSS Super Resolution with the built-in denoiser", d > 0.0005, "> 0.0005", "%.4f" % d)
		print("Look at pt_native.png, pt_rr_067.png and pt_dlss_sr_067.png: Ray Reconstruction should be as clean as pt_native or cleaner, with sharp texture and no smear.")
		print("The inputs of DLSS are in 1_*.png (Super Resolution) and 2_*.png (Ray Reconstruction); their ranges are in the UPSCALER DUMP lines of the log.")
		for st in stages:
			if st.has("rr_preset"):
				print("INFO Ray Reconstruction preset ", st["rr_preset"], ": ", "picture" if lums[st["name"]] > 0.03 else "BLACK", " (lum %.3f)" % lums[st["name"]])
	print("RESULT ", "PASS" if failures == 0 else "FAIL (%d checks)" % failures)
