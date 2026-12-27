@tool
extends Node3D
# Builds a room with pillars, bakes it with LightmapGI.bake_to_file and prints the stats.
# Arguments after "--": quality=0..3 pillars=N bounces=N denoise=0|1 denoiser=jnlm|oidn oidn_archive=path texel=F(texel scale) probes=0|1 out=name
# rq=0|1 sets rendering/lightmapping/bake_performance/use_ray_queries
# submit=N sets rendering/lightmapping/bake_performance/max_submit_time_ms (0 = one pass per GPU submission)

func _arg(name: String, default):
	for a in OS.get_cmdline_user_args():
		if a.begins_with(name + "="):
			return a.substr(name.length() + 1)
	return default

func _mesh(size: Vector3) -> MeshInstance3D:
	var m := BoxMesh.new()
	m.size = size
	m.add_uv2 = true
	var mi := MeshInstance3D.new()
	mi.mesh = m
	mi.gi_mode = GeometryInstance3D.GI_MODE_STATIC
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.8, 0.75, 0.7)
	m.material = mat
	return mi

func _ready() -> void:
	await _run()

func _run() -> void:
	var quality := int(_arg("quality", "0"))
	var pillars := int(_arg("pillars", "6"))
	var bounces := int(_arg("bounces", "3"))
	var denoise := int(_arg("denoise", "1"))
	var tscale := float(_arg("texel", "1.0"))
	var probes := int(_arg("probes", "0"))
	var out := str(_arg("out", "bake"))
	if _arg("preview", "") != "":
		EditorInterface.get_editor_settings().set_setting("filesystem/tools/lightmap_gi/bake_preview", int(_arg("preview", "1")) == 1)
	if _arg("rq", "") != "":
		ProjectSettings.set_setting("rendering/lightmapping/bake_performance/use_ray_queries", int(_arg("rq", "0")) == 1)
	if _arg("submit", "") != "":
		ProjectSettings.set_setting("rendering/lightmapping/bake_performance/max_submit_time_ms", int(_arg("submit", "150")))
	if _arg("denoiser", "") == "oidn":
		ProjectSettings.set_setting("rendering/lightmapping/denoising/denoiser", 1)
	# oidn_archive=<path>: install the OIDN package from the catalog entry (misc/noa/extensions/catalog/oidn.json)
	# the way the Package Manager does, from an archive that is already downloaded.
	if _arg("oidn_archive", "") != "":
		if not _install_oidn(str(_arg("oidn_archive", ""))):
			get_tree().quit(2)
			return
	var root := Node3D.new()
	root.name = "Level"
	add_child(root)
	var floor_m := _mesh(Vector3(20, 0.5, 20))
	floor_m.position = Vector3(0, -0.25, 0)
	root.add_child(floor_m)
	# overlap=<m>: the walls reach this far into the floor (default: they only touch it), to check light leaking at the edges.
	var overlap := float(_arg("overlap", "0"))
	for w in [[Vector3(20, 6, 0.5), Vector3(0, 3, -10)], [Vector3(20, 6, 0.5), Vector3(0, 3, 10)], [Vector3(0.5, 6, 20), Vector3(-10, 3, 0)], [Vector3(0.5, 6, 20), Vector3(10, 3, 0)]]:
		var wsize: Vector3 = w[0]
		wsize.y += overlap
		var wm := _mesh(wsize)
		wm.position = w[1] + Vector3(0, -overlap / 2.0, 0)
		root.add_child(wm)
	var ceil_m := _mesh(Vector3(20, 0.5, 20))
	ceil_m.position = Vector3(0, 6.25, 0)
	root.add_child(ceil_m)
	for i in pillars:
		var p := _mesh(Vector3(1, 6, 1))
		p.position = Vector3(-8 + (i % 5) * 4.0, 3, -6 + (i / 5) * 4.0)
		root.add_child(p)
	for i in 3:
		var l := OmniLight3D.new()
		l.position = Vector3(-6 + i * 6, 4, 0)
		l.omni_range = 14
		l.light_energy = 3.0
		l.light_bake_mode = Light3D.BAKE_STATIC
		root.add_child(l)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	sun.light_bake_mode = Light3D.BAKE_STATIC
	root.add_child(sun)
	var lg := LightmapGI.new()
	lg.quality = quality
	lg.texel_scale = tscale
	if _arg("bias", "") != "":
		lg.bias = float(_arg("bias", "0.0005"))
	lg.bounces = bounces
	lg.use_denoiser = denoise == 1
	lg.generate_probes_subdiv = LightmapGI.GENERATE_PROBES_SUBDIV_8 if probes == 1 else LightmapGI.GENERATE_PROBES_DISABLED
	lg.environment_mode = LightmapGI.ENVIRONMENT_MODE_CUSTOM_COLOR
	lg.environment_custom_color = Color(0.3, 0.4, 0.6)
	root.add_child(lg)
	for n in root.get_children():
		n.owner = self
	lg.owner = self
	# extra_gi=<n>: n more (empty) LightmapGI nodes in the scene, to check the "too many lightmaps" note of the Lighting window.
	for i in int(_arg("extra_gi", "0")):
		var extra := LightmapGI.new()
		extra.name = "ExtraGI%d" % i
		root.add_child(extra)
		extra.owner = self
	var mode := str(_arg("mode", "bake"))
	if mode == "cancel":
		var cdata := LightmapGIData.new()
		cdata.take_over_path("res://" + out + ".lmbake")
		lg.light_data = cdata
		await _cancel_check(root, lg)
		return
	if mode == "stale":
		var sdata := LightmapGIData.new()
		sdata.take_over_path("res://" + out + ".lmbake")
		lg.light_data = sdata
		await _stale_check(root, lg, out)
		return
	if mode == "preview":
		var pdata := LightmapGIData.new()
		pdata.take_over_path("res://" + out + ".lmbake")
		lg.light_data = pdata
		await _preview_check(root, lg)
		return
	if mode == "edit" or mode == "close" or mode == "switch" or mode == "quit":
		var edata := LightmapGIData.new()
		edata.take_over_path("res://" + out + ".lmbake")
		lg.light_data = edata
		await _change_check(root, lg, mode)
		return
	if mode == "window":
		var data := LightmapGIData.new()
		data.take_over_path("res://" + out + ".lmbake")
		lg.light_data = data
		await _window_check(root, lg)
		return
	var t0 := Time.get_ticks_msec()
	var err := lg.bake_to_file(root, "res://" + out + ".lmbake")
	print("BAKE_RESULT err=", err, " wall_msec=", Time.get_ticks_msec() - t0)
	var s := lg.get_last_bake_stats()
	print("STATS ", JSON.stringify(s))
	for ph in s.get("phases", []):
		print("  PHASE %8.1f ms  %s" % [ph["msec"], ph["name"]])
	get_tree().quit(0 if err == OK else 1)

func _install_oidn(archive: String) -> bool:
	var entry_file := FileAccess.open(ProjectSettings.globalize_path("res://").path_join("../../../../misc/noa/extensions/catalog/oidn.json").simplify_path(), FileAccess.READ)
	var parsed: Dictionary = ExtensionCatalog.parse_entry(entry_file.get_as_text())
	var r: Dictionary = ExtensionCatalog.install_tool_archive(parsed["entry"], archive, true, ExtensionCatalog.get_host_key(), ExtensionCatalog.get_tools_dir())
	print("OIDN_INSTALL ", r["error"], " ", r["message"])
	return int(r["error"]) == OK

# Starts a background bake, cancels it after a few seconds and checks that the editor stayed responsive and idle again.
func _cancel_check(root: Node, lg: LightmapGI) -> void:
	for i in 5:
		await get_tree().process_frame
	var dock := _find_class(EditorInterface.get_base_control(), "LightingWindow")
	dock.call("make_visible")
	dock.call("refresh")
	dock.call("bake")
	var frames := 0
	var t0 := Time.get_ticks_msec()
	while dock.call("is_baking") and Time.get_ticks_msec() - t0 < float(_arg("cancel_after_ms", "4000")):
		await get_tree().process_frame
		frames += 1
	print("CANCEL baking_before_cancel=", dock.call("is_baking"), " frames=", frames)
	await _shot("lighting_baking")
	dock.call("cancel_bake")
	var t1 := Time.get_ticks_msec()
	while dock.call("is_baking") and Time.get_ticks_msec() - t1 < 60000:
		await get_tree().process_frame
	print("CANCEL stopped=", not dock.call("is_baking"), " after_msec=", Time.get_ticks_msec() - t1, " light_data_textures=", lg.light_data.get_class() if lg.light_data else "none")
	print("RESULT: ", "PASS" if not dock.call("is_baking") and frames > 10 else "FAIL")
	get_tree().quit(0)

# Bakes, then changes the scene step by step and looks at the "up to date" line of the Lighting window.
func _stale_check(root: Node, lg: LightmapGI, out: String) -> void:
	for i in 5:
		await get_tree().process_frame
	var dock := _find_class(EditorInterface.get_base_control(), "LightingWindow")
	dock.call("make_visible")
	dock.call("refresh")
	await _shot("stale_0_not_baked")
	dock.call("bake")
	while dock.call("is_baking"):
		await get_tree().process_frame
	for i in 5:
		await get_tree().process_frame
	dock.call("refresh")
	await _shot("stale_1_fresh")
	var reloaded = ResourceLoader.load("res://" + out + ".lmbake", "", ResourceLoader.CACHE_MODE_IGNORE)
	var inputs: Dictionary = reloaded.get("bake_inputs") if reloaded else {}
	print("STALE saved_inputs meshes=", inputs.get("meshes", {}).size(), " lights=", inputs.get("lights", {}).size(), " has_settings=", inputs.has("settings"))
	var moved := false
	for n in root.get_children():
		if n is MeshInstance3D and not moved:
			n.position += Vector3(0.3, 0, 0)
			moved = true
		elif n is Light3D:
			n.light_energy *= 2.0
			break
	lg.bounces = 1
	await get_tree().process_frame
	dock.call("refresh")
	await get_tree().process_frame
	await _shot("stale_2_changed")
	print("RESULT: ", "PASS" if inputs.get("meshes", {}).size() > 0 else "FAIL")
	get_tree().quit(0)

# Watches a background bake with the progressive preview: screenshots during the bake and after it.
func _preview_check(root: Node, lg: LightmapGI) -> void:
	for i in 5:
		await get_tree().process_frame
	var dock := _find_class(EditorInterface.get_base_control(), "LightingWindow")
	dock.call("make_visible")
	dock.call("refresh")
	var t0 := Time.get_ticks_msec()
	dock.call("bake")
	print("PREVIEW bake_started_at_ms=", t0)
	var shots := 0
	var next_shot := float(_arg("shot_every_ms", "4000"))
	while dock.call("is_baking"):
		await get_tree().process_frame
		if Time.get_ticks_msec() - t0 > next_shot:
			await _shot("preview_%d" % shots)
			print("PREVIEW shot ", shots, " at_ms=", Time.get_ticks_msec())
			shots += 1
			next_shot += float(_arg("shot_every_ms", "4000"))
	print("PREVIEW finished_at_ms=", Time.get_ticks_msec(), " wall=", Time.get_ticks_msec() - t0)
	for i in 10:
		await get_tree().process_frame
	await _shot("preview_final")
	print("RESULT: ", "PASS" if lg.light_data and lg.light_data.lightmap_textures.size() > 0 else "FAIL")
	get_tree().quit(0)

# Changes the scene while a background bake runs: "edit" moves a mesh, "close" frees the scene, "switch" only takes it out of the tree, "quit" quits the editor.
func _change_check(root: Node, lg: LightmapGI, mode: String) -> void:
	for i in 5:
		await get_tree().process_frame
	var dock := _find_class(EditorInterface.get_base_control(), "LightingWindow")
	dock.call("make_visible")
	dock.call("refresh")
	dock.call("bake")
	var t0 := Time.get_ticks_msec()
	while dock.call("is_baking") and Time.get_ticks_msec() - t0 < float(_arg("change_after_ms", "3000")):
		await get_tree().process_frame
	var still: bool = dock.call("is_baking")
	if mode == "quit":
		# Quit the editor while the bake runs: must end cleanly (exit code 0), without waiting for the bake to finish.
		print("CHANGE mode=quit was_baking=", still)
		print("RESULT: ", "PASS" if still else "FAIL")
		get_tree().quit(0 if still else 1)
		return
	var lg_id := lg.get_instance_id()
	if mode == "edit":
		for n in root.get_children():
			if n is MeshInstance3D:
				n.position += Vector3(0.5, 0, 0)
				break
	else:
		root.get_parent().remove_child(root)
		if mode == "close":
			root.queue_free()
	var t1 := Time.get_ticks_msec()
	while dock.call("is_baking") and Time.get_ticks_msec() - t1 < 120000:
		await get_tree().process_frame
	for i in 10:
		await get_tree().process_frame
	var alive := is_instance_valid(instance_from_id(lg_id))
	print("CHANGE mode=", mode, " was_baking=", still, " finished=", not dock.call("is_baking"), " node_alive=", alive, " has_textures=", alive and lg.light_data != null and lg.light_data.get_class() != "" and lg.light_data.get("lightmap_textures") != null)
	if mode == "switch":
		# The scene was only taken out of the tree: free it now, so that nothing is reported as leaked at exit.
		root.queue_free()
		for i in 5:
			await get_tree().process_frame
	var ok: bool = still and not dock.call("is_baking")
	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit(0 if ok else 1)

func _find_class(node: Node, cls: String) -> Node:
	if node.get_class() == cls:
		return node
	for c in node.get_children():
		var r := _find_class(c, cls)
		if r:
			return r
	return null

func _shot(name: String) -> void:
	# The editor only draws when something asks for it; without this the wait below can last forever.
	EditorInterface.get_base_control().queue_redraw()
	await RenderingServer.frame_post_draw
	var img := EditorInterface.get_base_control().get_viewport().get_texture().get_image()
	img.save_png("/tmp/" + name + ".png")

# Opens the Lighting window, takes screenshots before and after a bake (the bake teaches the estimate).
func _window_check(root: Node, lg: LightmapGI) -> void:
	for i in 5:
		await get_tree().process_frame
	# Start without learned speed so that the test does not depend on earlier bakes.
	DirAccess.remove_absolute(EditorInterface.get_editor_paths().get_config_dir().path_join("lightmap_bake_calibration.json"))
	var dock := _find_class(EditorInterface.get_base_control(), "LightingWindow")
	print("WINDOW found=", dock != null)
	dock.call("make_visible")
	dock.call("refresh")
	print("INFO_BEFORE\n", dock.call("get_info_text"))
	await _shot("lighting_before")
	var est_before: float = dock.call("get_estimated_msec")
	dock.call("bake")
	# With "Bake In Background" the call returns at once; the editor keeps running frames while the bake works.
	var frames := 0
	var t_start := Time.get_ticks_msec()
	while dock.call("is_baking"):
		await get_tree().process_frame
		frames += 1
	print("BACKGROUND frames_during_bake=", frames, " wall_msec=", Time.get_ticks_msec() - t_start)
	dock.call("refresh")
	var measured: float = lg.get_last_bake_stats().get("total_msec", 0.0)
	print("INFO_AFTER_BAKE\n", dock.call("get_info_text"))
	await _shot("lighting_after_bake")
	var est_after: float = dock.call("get_estimated_msec")
	# The estimate after a bake must be close to what that bake took (the model is fitted to it); an
	# estimate made before the first bake on this machine does not exist (0).
	var ok := est_after > 0.0 and absf(est_after - measured) < 0.3 * measured
	print("ESTIMATE before_bake=", est_before, " after_bake=", est_after, " measured=", measured)
	print("RESULT: ", "PASS" if ok else "FAIL")
	lg.bounces = 5
	lg.quality = LightmapGI.BAKE_QUALITY_HIGH
	dock.call("refresh")
	print("INFO_MORE_BOUNCES\n", dock.call("get_info_text"))
	await _shot("lighting_more_bounces")
	get_tree().quit(0)
