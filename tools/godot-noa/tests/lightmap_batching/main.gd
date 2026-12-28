extends Node3D
# Counts draw calls of a baked-looking interior and what splits them. No real bake: the lightmap is a synthetic
# texture array, so the render path is the same as for a baked scene but the test starts in seconds.
# Arguments after "--": rooms=N props=N meshes=N mats=N lightmap=none|one|per_room|per_mesh|pages merge=0|1 frames=N dyn_light=0|1
# Prints one line: BATCH {...}

func _arg(n: String, d: String) -> String:
	for a in OS.get_cmdline_user_args():
		if a.begins_with(n + "="):
			return a.substr(n.length() + 1)
	return d

func _ready() -> void:
	var rooms := int(_arg("rooms", "20"))
	var props := int(_arg("props", "60"))
	var mesh_kinds := int(_arg("meshes", "8"))
	var mat_kinds := int(_arg("mats", "4"))
	var lm_mode := str(_arg("lightmap", "one"))
	var merge := int(_arg("merge", "0")) == 1
	var frames := int(_arg("frames", "120"))
	var rng := RandomNumberGenerator.new()
	rng.seed = 7

	var mats: Array[StandardMaterial3D] = []
	for i in mat_kinds:
		var m := StandardMaterial3D.new()
		m.albedo_color = Color.from_hsv(float(i) / mat_kinds, 0.4, 0.8)
		mats.append(m)
	var prop_meshes: Array[Mesh] = []
	for i in mesh_kinds:
		var pm: PrimitiveMesh
		match i % 4:
			0:
				pm = BoxMesh.new()
				pm.size = Vector3(0.4 + 0.1 * i, 0.5, 0.4)
			1:
				pm = SphereMesh.new()
				pm.radius = 0.25 + 0.02 * i
				pm.height = pm.radius * 2.0
			2:
				pm = CylinderMesh.new()
				pm.top_radius = 0.2
				pm.bottom_radius = 0.2
				pm.height = 0.6 + 0.05 * i
			3:
				pm = CapsuleMesh.new()
				pm.radius = 0.2
				pm.height = 0.8
		pm.add_uv2 = true
		prop_meshes.append(pm)
	var wall_mesh := BoxMesh.new()
	wall_mesh.size = Vector3(10, 3, 0.3)
	wall_mesh.add_uv2 = true
	var floor_mesh := BoxMesh.new()
	floor_mesh.size = Vector3(10, 0.3, 10)
	floor_mesh.add_uv2 = true

	var gi_root := Node3D.new()
	gi_root.name = "Scene"
	add_child(gi_root)
	var room_nodes: Array[Node3D] = []
	for r in rooms:
		var room := Node3D.new()
		room.name = "Room%d" % r
		room.position = Vector3((r % 5) * 11.0, 0, (r / 5) * 11.0)
		gi_root.add_child(room)
		room_nodes.append(room)
		var parts: Array = []  # [mesh, xform, material]
		parts.append([floor_mesh, Transform3D(Basis(), Vector3(0, -0.15, 0)), mats[0]])
		for w in 4:
			var b := Basis(Vector3.UP, w * PI / 2.0)
			parts.append([wall_mesh, Transform3D(b, b * Vector3(0, 1.5, -5.0)), mats[1 % mat_kinds]])
		for p in props:
			var kind := rng.randi() % mesh_kinds
			parts.append([prop_meshes[kind], Transform3D(Basis(Vector3.UP, rng.randf() * TAU), Vector3(rng.randf_range(-4.5, 4.5), 0.4, rng.randf_range(-4.5, 4.5))), mats[rng.randi() % mat_kinds]])
		if merge:
			# One mesh per material and room.
			var by_mat := {}
			for part in parts:
				if not by_mat.has(part[2]):
					by_mat[part[2]] = []
				by_mat[part[2]].append(part)
			for mat in by_mat:
				var st := SurfaceTool.new()
				var am := ArrayMesh.new()
				for part in by_mat[mat]:
					var src: Mesh = part[0]
					st.append_from(src, 0, part[1])
				st.commit(am)
				var mi := MeshInstance3D.new()
				mi.mesh = am
				mi.material_override = mat
				mi.gi_mode = GeometryInstance3D.GI_MODE_STATIC
				room.add_child(mi)
		else:
			for part in parts:
				var mi := MeshInstance3D.new()
				mi.mesh = part[0]
				mi.transform = part[1]
				mi.material_override = part[2]
				mi.gi_mode = GeometryInstance3D.GI_MODE_STATIC
				room.add_child(mi)

	# Synthetic lightmaps: gray layers, one slice per mesh instance.
	var meshes_all: Array[MeshInstance3D] = []
	for room in room_nodes:
		for c in room.get_children():
			if c is MeshInstance3D:
				meshes_all.append(c)
	if lm_mode != "none":
		var groups: Array = []  # each: [LightmapGI, Array of MeshInstance3D]
		var group_count := 1
		match lm_mode:
			"one": group_count = 1
			"per_room": group_count = rooms
			"per_mesh": group_count = meshes_all.size()
			"pages": group_count = maxi(1, rooms / 4)
		var per_group := int(ceil(float(meshes_all.size()) / group_count))
		for g in group_count:
			var gi := LightmapGI.new()
			gi.name = "GI%d" % g
			gi_root.add_child(gi)
			var data := LightmapGIData.new()
			var from := g * per_group
			var to := mini(meshes_all.size(), from + per_group)
			var images: Array[Image] = []
			for i in range(from, to):
				var img := Image.create(8, 8, false, Image.FORMAT_RGBAH)
				img.fill(Color(4.0, 0.2, 0.2, 1.0) if int(_arg("red", "0")) == 1 else Color(0.6, 0.6, 0.6, 1.0))
				images.append(img)
			if images.is_empty():
				continue
			var tex := Texture2DArray.new()
			tex.create_from_images(images)
			data.lightmap_textures = [tex]
			for i in range(from, to):
				data.add_user(gi.get_path_to(meshes_all[i]), Rect2(0, 0, 1, 1), i - from, -1)
			# bounds=1: give the lightmap real bounds (needs one probe point), as a bake with probes does.
			if int(_arg("bounds", "1")) == 1:
				var box := AABB()
				var first := true
				for i in range(from, to):
					var mi := meshes_all[i]
					var wb: AABB = mi.global_transform * mi.mesh.get_aabb()
					box = wb if first else box.merge(wb)
					first = false
				var sh := PackedColorArray()
				for k in 9:
					sh.append(Color(0, 0, 0, 0))
				data.set("probe_data", {"bounds": box, "interior": true, "points": PackedVector3Array([box.get_center()]), "sh": sh, "tetrahedra": PackedInt32Array(), "bsp": PackedInt32Array(), "baked_exposure": 1.0})
			gi.light_data = data
	var sun := DirectionalLight3D.new()
	sun.light_bake_mode = Light3D.BAKE_STATIC
	sun.shadow_enabled = int(_arg("shadows", "0")) == 1
	add_child(sun)
	var cam := Camera3D.new()
	var cpos := Vector3(25, 60, 60)
	var look := Vector3(25, 0, 20)
	if _arg("cam", "") == "room0":
		cpos = Vector3(0, 6, 0)
		look = Vector3(8, 0, 8)
	cam.look_at_from_position(cpos, look)
	cam.far = 500
	add_child(cam)
	cam.current = true

	var vp := get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(vp, true)
	for i in 30:
		await get_tree().process_frame
	var cpu := 0.0
	var gpu := 0.0
	var wall0 := Time.get_ticks_usec()
	for i in frames:
		await get_tree().process_frame
		cpu += RenderingServer.viewport_get_measured_render_time_cpu(vp)
		gpu += RenderingServer.viewport_get_measured_render_time_gpu(vp)
	var wall := (Time.get_ticks_usec() - wall0) / 1000.0 / frames
	var result := {
		"driver": RenderingServer.get_current_rendering_method(),
		"lightmap": lm_mode, "merge": merge, "rooms": rooms, "props": props, "meshes": mesh_kinds, "mats": mat_kinds,
		"instances": meshes_all.size(),
		"draw_calls": RenderingServer.viewport_get_render_info(vp, RenderingServer.VIEWPORT_RENDER_INFO_TYPE_VISIBLE, RenderingServer.VIEWPORT_RENDER_INFO_DRAW_CALLS_IN_FRAME),
		"objects": RenderingServer.viewport_get_render_info(vp, RenderingServer.VIEWPORT_RENDER_INFO_TYPE_VISIBLE, RenderingServer.VIEWPORT_RENDER_INFO_OBJECTS_IN_FRAME),
		"cpu_ms": snappedf(cpu / frames, 0.001), "gpu_ms": snappedf(gpu / frames, 0.001), "wall_ms": snappedf(wall, 0.01),
	}
	print("BATCH ", JSON.stringify(result))
	var shot := str(_arg("shot", ""))
	if shot != "":
		get_viewport().get_texture().get_image().save_png(shot)
	get_tree().quit(0)
