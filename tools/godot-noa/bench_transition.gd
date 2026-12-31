extends SceneTree
## Measures the GPU frame time after switching the RenderQuality level while the game runs.
##
## Run it windowed (not --headless) from a project made from the 3d_high template, with the GPU otherwise idle:
##     godot --path /path/to/project --script /path/to/tools/godot-noa/bench_transition.gd -- 3 4
## Arguments: <from level> <to level> [part]. Without a part the whole level is switched. With a part only that
## group of settings of the target level is applied on top of <from level>, to find out which one is expensive:
##     viewport, shadows, sdfgi_rays, sdfgi_history, fog, ssil
## tools/godot-noa/bench_transitions.sh runs all level pairs and all parts. Output lines start with TRANSITION.

var rid: RID


func _initialize() -> void:
	var main: Node = load("res://main.tscn").instantiate()
	get_root().add_child(main)
	if main.has_node("UI"):
		main.get_node("UI").visible = false
	rid = get_root().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(rid, true)
	_run.call_deferred()


func _run() -> void:
	var args := OS.get_cmdline_user_args()
	var from_level := int(args[0])
	var to_level := int(args[1])
	var part: String = args[2] if args.size() > 2 else ""
	var rq = Engine.get_singleton("RenderQuality")

	rq.set_level(from_level)
	var before := await _median(60, 60)
	if part.is_empty():
		rq.set_level(to_level)
	else:
		_apply_part(part)
	var after := await _median(60, 60)
	var later := await _median(200, 60)
	print("TRANSITION %s %d -> %d%s   before %.3f ms   after %.3f ms   200 frames later %.3f ms" % [
		RenderingServer.get_video_adapter_name(), from_level, to_level, "" if part.is_empty() else " (" + part + " only)", before, after, later])
	quit()


func _apply_part(part: String) -> void:
	match part:
		"viewport":
			get_root().msaa_3d = Viewport.MSAA_4X
			get_root().use_taa = true
			get_root().anisotropic_filtering_level = Viewport.ANISOTROPY_16X
			get_root().mesh_lod_threshold = 0.5
		"shadows":
			RenderingServer.directional_shadow_atlas_set_size(8192, true)
			get_root().positional_shadow_atlas_size = 8192
			RenderingServer.directional_soft_shadow_filter_set_quality(RenderingServer.SHADOW_QUALITY_SOFT_HIGH)
			RenderingServer.positional_soft_shadow_filter_set_quality(RenderingServer.SHADOW_QUALITY_SOFT_HIGH)
		"sdfgi_rays":
			RenderingServer.environment_set_sdfgi_ray_count(RenderingServer.ENV_SDFGI_RAY_COUNT_64)
		"sdfgi_history":
			RenderingServer.environment_set_sdfgi_frames_to_converge(RenderingServer.ENV_SDFGI_CONVERGE_IN_10_FRAMES)
		"fog":
			RenderingServer.environment_set_volumetric_fog_volume_size(96, 96)
		"ssil":
			RenderingServer.environment_set_ssil_quality(RenderingServer.ENV_SSIL_QUALITY_HIGH, false, 0.5, 4, 50.0, 300.0)
		_:
			push_error("unknown part " + part)


func _median(warmup: int, samples: int) -> float:
	for i in warmup:
		await process_frame
	var times: Array[float] = []
	for i in samples:
		await process_frame
		times.append(RenderingServer.viewport_get_measured_render_time_gpu(rid))
	times.sort()
	return times[times.size() / 2]
