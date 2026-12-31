extends Node3D
## Measures what plain, scriptless MeshInstance3D nodes cost.
## Arguments after `--`: --mode=cull|memory|shadow --n=2000 --kinds=8 --merge=0|1 --multimesh=0|1
## --lights=0 --movers=0 --sun=0|1 --frames=120 --range=40
## Sun cascade cache: --cascades=0|1 (cached_cascades/enabled) --camwalk=0.05 (camera moves this far along x per frame)
## --vrambudget=1 (godot_noa/memory/budget/vram_mb) --budgetframe=100 (set it at this frame) --sunyaw=0 (turns the sun by this many degrees per frame)

var args := {}
var sun_node: DirectionalLight3D

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--") and a.contains("="):
			var kv := a.substr(2).split("=", true, 1)
			args[kv[0]] = kv[1]
	var mode: String = args.get("mode", "cull")
	ProjectSettings.set_setting("rendering/lights_and_shadows/directional_shadow/cached_cascades/enabled", _i("cascades", 0) == 1)
	if args.has("vrambudget") and not args.has("budgetframe"):
		# Shared memory budget in MB (the kept shadow copies are the first thing it asks to give back).
		ProjectSettings.set_setting("godot_noa/memory/budget/vram_mb", _i("vrambudget", 0))
	if _i("nocache", 0) == 1:
		# Same placement of the cascades, but everything drawn every frame (to compare the pictures).
		ProjectSettings.set_setting("rendering/lights_and_shadows/positional_shadow/static_cache/min_static_casters", 100000)
	Engine.max_fps = 0
	if mode == "classes":
		_class_sizes()
	elif mode == "memory":
		await _memory_test()
	else:
		await _frame_test()
	get_tree().quit()

func _i(key: String, def: int) -> int:
	return int(args.get(key, str(def)))

func _rss_kb() -> int:
	var f := FileAccess.open("/proc/self/status", FileAccess.READ)
	while not f.eof_reached():
		var l := f.get_line()
		if l.begins_with("VmRSS:"):
			return int(l.split(" ", false)[1])
	return 0

func _memory_test() -> void:
	var n := _i("n", 20000)
	var box := BoxMesh.new()
	var mat := StandardMaterial3D.new()
	var root := Node3D.new()
	var m0 := OS.get_static_memory_usage()
	var r0 := _rss_kb()
	var t0 := Time.get_ticks_usec()
	for i in n:
		var mi := MeshInstance3D.new()
		mi.mesh = box
		mi.material_override = mat
		mi.position = Vector3(i % 100, (i / 100) % 100, i / 10000) * 3.0
		root.add_child(mi)
	var t1 := Time.get_ticks_usec()
	var m1 := OS.get_static_memory_usage()
	var r1 := _rss_kb()
	print("RESULT memory nodes_build_ms=%.1f static_bytes_per_node=%d rss_kb_per_node=%.2f" % [(t1 - t0) / 1000.0, (m1 - m0) / n, float(r1 - r0) / n])
	# Pack and instantiate again to get the scene-load time.
	for c in root.get_children():
		c.owner = root
	var ps := PackedScene.new()
	ps.pack(root)
	var t2 := Time.get_ticks_usec()
	var inst := ps.instantiate()
	var t3 := Time.get_ticks_usec()
	add_child(inst)
	var t4 := Time.get_ticks_usec()
	var r2 := _rss_kb()
	var m2 := OS.get_static_memory_usage()
	print("RESULT load instantiate_ms=%.1f enter_tree_ms=%.1f static_bytes_per_node=%d rss_kb_per_node=%.2f" % [(t3 - t2) / 1000.0, (t4 - t3) / 1000.0, (m2 - m1) / n, float(r2 - r1) / n])
	inst.queue_free()
	await get_tree().process_frame
	await get_tree().process_frame
	var t5 := Time.get_ticks_usec()
	root.queue_free()
	await get_tree().process_frame
	print("RESULT free ms=%.1f" % [(Time.get_ticks_usec() - t5) / 1000.0])
	# Same objects without the node layer: only RenderingServer instances.
	var scenario := get_world_3d().scenario
	var rids: Array[RID] = []
	var rr0 := _rss_kb()
	var rm0 := OS.get_static_memory_usage()
	var t6 := Time.get_ticks_usec()
	for i in n:
		var rid := RenderingServer.instance_create2(box.get_rid(), scenario)
		RenderingServer.instance_set_transform(rid, Transform3D(Basis(), Vector3(i % 100, (i / 100) % 100, i / 10000) * 3.0))
		RenderingServer.instance_geometry_set_material_override(rid, mat.get_rid())
		rids.append(rid)
	var t7 := Time.get_ticks_usec()
	print("RESULT rs_only build_ms=%.1f static_bytes_per_instance=%d rss_kb_per_instance=%.2f" % [(t7 - t6) / 1000.0, (OS.get_static_memory_usage() - rm0) / n, float(_rss_kb() - rr0) / n])
	for r in rids:
		RenderingServer.free_rid(r)

func _class_sizes() -> void:
	var n := 20000
	for cn in ["Node", "Node3D", "VisualInstance3D", "GeometryInstance3D", "MeshInstance3D", "Node2D", "Sprite2D", "CanvasItem", "Control", "Label"]:
		var keep: Array = []
		var m0 := OS.get_static_memory_usage()
		for i in n:
			keep.append(ClassDB.instantiate(cn))
		var per := (OS.get_static_memory_usage() - m0 - n * 16) / n
		print("RESULT class %s bytes_per_node=%d" % [cn, per])
		for k in keep:
			if k is Node:
				k.free()
	# With a mesh set, with a material override, and with a Sprite2D texture
	var keep2: Array = []
	var box := BoxMesh.new()
	var m1 := OS.get_static_memory_usage()
	for i in n:
		var mi := MeshInstance3D.new()
		mi.mesh = box
		keep2.append(mi)
	print("RESULT class MeshInstance3D+mesh bytes_per_node=%d" % [(OS.get_static_memory_usage() - m1 - n * 16) / n])
	for k in keep2:
		k.free()

func _make_materials(kinds: int) -> Array[StandardMaterial3D]:
	var mats: Array[StandardMaterial3D] = []
	for k in kinds:
		var m := StandardMaterial3D.new()
		m.albedo_color = Color.from_hsv(float(k) / kinds, 0.6, 0.9)
		mats.append(m)
	return mats

func _frame_test() -> void:
	var mode: String = args.get("mode", "cull")
	var n := _i("n", 2000)
	var kinds := _i("kinds", 8)
	var merge := _i("merge", 0) == 1
	var mm := _i("multimesh", 0) == 1
	var lights := _i("lights", 0)
	var movers := _i("movers", 0)
	var frames := _i("frames", 120)
	var light_range := float(args.get("range", "40"))
	var mats := _make_materials(kinds)
	var box: Mesh = BoxMesh.new()
	box.size = Vector3(1, 2, 1)
	if _i("lod", 0) == 1:
		# A sphere with levels of detail, made like the importer does it for every imported mesh.
		var sph := SphereMesh.new()
		sph.radial_segments = 64
		sph.rings = 32
		sph.height = 2.0
		var im := ImporterMesh.new()
		im.add_surface(Mesh.PRIMITIVE_TRIANGLES, sph.get_mesh_arrays(), [], {}, null, "s")
		im.generate_lods(25.0, 25.0, [])
		print("RESULT lod_count=%d" % im.get_surface_lod_count(0))
		box = im.get_mesh()
	var side := int(ceil(sqrt(float(n))))
	var spacing := 3.0

	var cam := Camera3D.new()
	cam.far = 2000.0
	if args.get("cam", "wide") == "near":
		cam.position = Vector3(30, 22, 34)
		add_child(cam)
		cam.look_at(Vector3(30, 0, 8))
	else:
		cam.position = Vector3(side * spacing * 0.5, side * spacing * 0.6, side * spacing * 0.9)
		add_child(cam)
		cam.look_at(Vector3(side * spacing * 0.5, 0, side * spacing * 0.4))
	cam.current = true

	var cam_base := cam.position
	var cam_target := Vector3(30, 0, 8) if args.get("cam", "wide") == "near" else Vector3(side * spacing * 0.5, 0, side * spacing * 0.4)
	var transforms: Array[Transform3D] = []
	for i in n:
		transforms.append(Transform3D(Basis(), Vector3(i % side, 0.0, i / side) * spacing))

	if merge:
		for k in kinds:
			var st := SurfaceTool.new()
			st.begin(Mesh.PRIMITIVE_TRIANGLES)
			st.set_material(mats[k])
			var any := false
			for i in range(k, n, kinds):
				st.append_from(box, 0, transforms[i])
				any = true
			if any:
				var mi := MeshInstance3D.new()
				mi.mesh = st.commit()
				add_child(mi)
	elif mm:
		for k in kinds:
			var m := MultiMesh.new()
			m.transform_format = MultiMesh.TRANSFORM_3D
			m.mesh = box
			m.instance_count = (n - k + kinds - 1) / kinds
			var j := 0
			for i in range(k, n, kinds):
				m.set_instance_transform(j, transforms[i])
				j += 1
			var mmi := MultiMeshInstance3D.new()
			mmi.multimesh = m
			mmi.material_override = mats[k]
			add_child(mmi)
	else:
		for i in n:
			var mi := MeshInstance3D.new()
			mi.mesh = box
			mi.material_override = mats[i % kinds]
			mi.transform = transforms[i]
			add_child(mi)

	if _i("sun", 0) == 1:
		sun_node = DirectionalLight3D.new()
		sun_node.shadow_enabled = true
		sun_node.rotation_degrees = Vector3(-60, 30, 0)
		add_child(sun_node)
	var ltype: String = args.get("lighttype", "cube")
	for l in lights:
		var pos := Vector3((l % 8) * 18.0 + 8.0, 8.0, (l / 8) * 18.0 + 10.0)
		if ltype == "spot":
			var sp := SpotLight3D.new()
			sp.spot_range = light_range
			sp.spot_angle = 75.0
			sp.shadow_enabled = true
			sp.light_energy = 3.0
			sp.position = pos
			sp.rotation_degrees = Vector3(-90, 0, 0)
			add_child(sp)
		else:
			var o := OmniLight3D.new()
			o.omni_range = light_range
			o.shadow_enabled = true
			o.light_energy = 3.0
			o.omni_shadow_mode = OmniLight3D.SHADOW_DUAL_PARABOLOID if ltype == "dp" else OmniLight3D.SHADOW_CUBE
			o.position = pos
			add_child(o)
	if _i("ground", 1) == 1:
		var ground := MeshInstance3D.new()
		var pm := BoxMesh.new()
		pm.size = Vector3(side * spacing * 2.0, 0.2, side * spacing * 2.0)
		ground.mesh = pm
		ground.position = Vector3(side * spacing * 0.5, -1.1, side * spacing * 0.5)
		add_child(ground)

	# A static alpha tested caster whose texture is updated at runtime (events test).
	var tex_img: Image = null
	var tex_res: ImageTexture = null
	if _i("events", 0) == 1:
		tex_img = Image.create(16, 16, false, Image.FORMAT_RGBA8)
		tex_img.fill(Color(1, 1, 1, 1))
		tex_res = ImageTexture.create_from_image(tex_img)
		var am := StandardMaterial3D.new()
		am.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR
		am.albedo_texture = tex_res
		var amb := BoxMesh.new()
		amb.size = Vector3(6, 0.3, 6)
		var amesh := MeshInstance3D.new()
		amesh.mesh = amb
		amesh.material_override = am
		amesh.position = Vector3(26.0, 4.0, 14.0)
		add_child(amesh)

	var mover_nodes: Array[MeshInstance3D] = []
	for i in movers:
		var mi := MeshInstance3D.new()
		mi.mesh = box
		mi.material_override = mats[0]
		mi.position = Vector3(8.0 + i * 2.0, 1.0, 8.0)
		add_child(mi)
		mover_nodes.append(mi)

	var vp := get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(vp, true)
	var cpu_times: Array[float] = []
	var static_nodes: Array[MeshInstance3D] = []
	for c in get_children():
		if c is MeshInstance3D and c.mesh == box:
			static_nodes.append(c)
	var light_nodes: Array[Node3D] = []
	for c in get_children():
		if c is OmniLight3D or c is SpotLight3D:
			light_nodes.append(c)
	var shot_prefix: String = args.get("shots", "")
	var times: Array[float] = []
	var calls := 0
	var objs := 0
	for f in frames + 30:
		for j in mover_nodes.size():
			mover_nodes[j].position.x = 8.0 + j * 2.0 + sin(f * 0.1) * 3.0
		# Events on things that were static for a while, to check the cache notices them.
		if _i("events", 0) == 1:
			if f == 80 and static_nodes.size() > 20:
				static_nodes[10].position += Vector3(0, 3, 0)
			elif f == 110 and static_nodes.size() > 20:
				static_nodes[20].visible = false
			elif f == 140 and light_nodes.size() > 0:
				light_nodes[0].position += Vector3(2, 0, 2)
			elif f == 170 and static_nodes.size() > 30:
				var m := StandardMaterial3D.new()
				static_nodes[30].material_override = m
				static_nodes[30].scale = Vector3(1, 4, 1)
			elif f == 185 and tex_img != null:
				for y in 16:
					for x in 16:
						tex_img.set_pixel(x, y, Color(1, 1, 1, 1.0 if (x / 4 + y / 4) % 2 == 0 else 0.0))
				tex_res.update(tex_img)
		if args.has("budgetframe") and f == _i("budgetframe", 0):
			# The budget shrinks while the game runs: the kept copies must go.
			ProjectSettings.set_setting("godot_noa/memory/budget/vram_mb", _i("vrambudget", 0))
		if args.has("camwalk"):
			cam.position.x += float(args["camwalk"])
		if args.has("sunyaw") and sun_node != null:
			sun_node.rotation_degrees.y += float(args["sunyaw"])
		if _i("camorbit", 0) == 1:
			# Slow dolly so that the levels of detail of the meshes change while the lights stay still.
			cam.position = cam_base + (cam_base - cam_target).normalized() * (sin(f * 0.04) + 1.0) * float(_i("camrange", 60))
			cam.look_at(cam_target)
		if _i("lightmove", 0) == 1 and light_nodes.size() > 0:
			light_nodes[0].position.x = 8.0 + sin(f * 0.05) * 4.0
		if _i("allmove", 0) == 1:
			for k in range(0, static_nodes.size(), 4):
				static_nodes[k].position.y = sin(f * 0.1 + k) * 0.3
		var t := Time.get_ticks_usec()
		await RenderingServer.frame_post_draw
		if shot_prefix != "" and f in [60, 81, 82, 100, 111, 112, 130, 141, 142, 160, 171, 172, 186, 200]:
			get_viewport().get_texture().get_image().save_png("%s_%d.png" % [shot_prefix, f])
		var dt := (Time.get_ticks_usec() - t) / 1000.0
		if f >= 30:
			times.append(dt)
			cpu_times.append(RenderingServer.viewport_get_measured_render_time_cpu(vp) + RenderingServer.get_frame_setup_time_cpu())
		calls = int(RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME))
		objs = int(RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_OBJECTS_IN_FRAME))
	if args.has("shot"):
		await RenderingServer.frame_post_draw
		get_viewport().get_texture().get_image().save_png(args["shot"])
	times.sort()
	cpu_times.sort()
	var med := times[times.size() / 2]
	var best := times[0]
	var rd := RenderingServer.get_rendering_device()
	var tex_mb := (rd.get_memory_usage(RenderingDevice.MEMORY_TEXTURES) / 1048576.0) if rd else 0.0
	print("RESULT tex_mem_mb=%.1f" % tex_mb)
	print("RESULT %s n=%d kinds=%d merge=%d mm=%d lights=%d movers=%d sun=%d median_ms=%.2f best_ms=%.2f cpu_render_ms=%.2f draw_calls=%d objects=%d" % [mode, n, kinds, int(merge), int(mm), lights, movers, _i("sun", 0), med, best, cpu_times[cpu_times.size() / 2], calls, objs])
