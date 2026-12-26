extends SceneTree
## Measures the GPU frame time of the 3d_high / 3d_light template for each RenderQuality level, and for
## Ultra with single settings turned back to the High value. This shows which setting makes Ultra expensive.
##
## Run it windowed (not --headless) on the GPU you want to measure, from a project made from the template:
##     godot --path /path/to/project --script /path/to/tools/godot-noa/bench_quality.gd
## Close other GPU programs first, otherwise the numbers jump. Output lines start with BENCH.

var warmup_frames := 40
var sample_frames := 120

var env: Environment
var rid: RID


func _initialize() -> void:
	# Optional: godot ... --script bench_quality.gd -- 10 30   (warm-up frames, sampled frames)
	var args := OS.get_cmdline_user_args()
	if args.size() >= 2:
		warmup_frames = int(args[0])
		sample_frames = int(args[1])
	var main: Node = load("res://main.tscn").instantiate()
	get_root().add_child(main)
	env = main.get_node("WorldEnvironment").environment
	rid = get_root().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(rid, true)
	_run.call_deferred()


func _run() -> void:
	var rq = Engine.get_singleton("RenderQuality")
	print("BENCH gpu=", RenderingServer.get_video_adapter_name(), " size=", get_root().size)
	for level in [1, 2, 3, 4]:
		rq.set_level(level)
		await _measure("level " + rq.get_level_name(level))

	var variants := {
		"ultra, MSAA 2x": func(): get_root().msaa_3d = Viewport.MSAA_2X,
		"ultra, no MSAA": func(): get_root().msaa_3d = Viewport.MSAA_DISABLED,
		"ultra, no SMAA": func(): get_root().screen_space_aa = Viewport.SCREEN_SPACE_AA_DISABLED,
		"ultra, SSAO medium half size": func(): RenderingServer.environment_set_ssao_quality(RenderingServer.ENV_SSAO_QUALITY_MEDIUM, true, 0.5, 2, 50.0, 300.0),
		"ultra, SSIL low half size": func(): RenderingServer.environment_set_ssil_quality(RenderingServer.ENV_SSIL_QUALITY_LOW, true, 0.5, 4, 50.0, 300.0),
		"ultra, SSR half size": func(): RenderingServer.environment_set_ssr_half_size(true),
		"ultra, directional shadow 4096": func(): RenderingServer.directional_shadow_atlas_set_size(4096, true),
		"ultra, positional atlas 4096": func(): get_root().positional_shadow_atlas_size = 4096,
		"ultra, shadow filter medium": func(): _shadow_filter(RenderingServer.SHADOW_QUALITY_SOFT_MEDIUM),
		"ultra, volumetric fog 64": func(): RenderingServer.environment_set_volumetric_fog_volume_size(64, 64),
		"ultra, aniso 8x": func(): get_root().anisotropic_filtering_level = Viewport.ANISOTROPY_8X,
		"ultra, LOD threshold 1": func(): get_root().mesh_lod_threshold = 1.0,
		"ultra, SSAO off": func(): env.ssao_enabled = false,
		"ultra, SSIL off": func(): env.ssil_enabled = false,
		"ultra, SSR off": func(): env.ssr_enabled = false,
		"ultra, glow off": func(): env.glow_enabled = false,
	}
	for name in variants:
		rq.set_level(4)
		await process_frame
		variants[name].call()
		await _measure(name)
	quit()


func _shadow_filter(quality: int) -> void:
	RenderingServer.directional_soft_shadow_filter_set_quality(quality)
	RenderingServer.positional_soft_shadow_filter_set_quality(quality)


func _measure(label: String) -> void:
	for i in warmup_frames:
		await process_frame
	var times: Array[float] = []
	for i in sample_frames:
		await process_frame
		times.append(RenderingServer.viewport_get_measured_render_time_gpu(rid))
	times.sort()
	print("BENCH %-34s median %.3f ms   p95 %.3f ms" % [label, times[times.size() / 2], times[int(times.size() * 0.95)]])
