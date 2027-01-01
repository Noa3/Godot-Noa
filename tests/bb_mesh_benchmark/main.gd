extends Node3D
# BBMesh benchmark. Run (from this folder), for example:
#   godot --path . -- --mode=normal --out=normal.json --shots=shots_normal
#   godot --path . -- --mode=bbmesh --out=bb.json --shots=shots_bb
#   godot --path . -- --mode=bbmesh --view-budget=1500000 --out=bb_view.json
#   godot --path . -- --mode=bbmesh --gpu=1 --gpu-culling=1 --out=bb_gpu.json   (Forward+, GPU cluster draw)
# Options: --mode=normal|bbmesh  --budget=N (per instance)  --view-budget=N (whole view)
#          --gpu=0|1 (cluster selection and draw on the GPU)  --gpu-culling=0|1 (frustum and normal cone culling)  --gpu-occlusion=0|1|2 (two-pass Hi-Z; 2 = fallback frames only)  --scene=open|occluded|heavy (occluded: a row of walls hides a dense block of meshes; heavy: a thick dense field in front of the camera, most meshes hide behind nearer ones)
#          --threshold=PX  --instances=N  --warmup=N  --frames=N  --shots=DIR  --shot-every=N
# Results are written as JSON (--out) and printed. Compare the shots of two modes
# frame by frame to judge popping (tools: compare_shots.py).

var mode := "bbmesh"
var budget := 0
var view_budget := 0
var threshold := 1.0
var instance_count := 120
var warmup := 120
var frames := 600
var shots_dir := ""
var shot_every := 4
var out_path := ""
var use_gpu := false
var gpu_culling := true
var gpu_occlusion := false
var scene_kind := "open"
var gpu_cluster_instances: Array[BBMeshInstance] = []

var cam: Camera3D
var frame := 0
var cpu_ms: Array[float] = []
var gpu_ms: Array[float] = []
var prims: Array[float] = []
var view_tris: Array[float] = []
var sched_ms: Array[float] = []
var last_ticks := 0
var vp_rid: RID

func _arg(name: String, default: String) -> String:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--" + name + "="):
			return a.substr(name.length() + 3)
	return default

func _make_heightfield(n: int) -> ArrayMesh:
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	var noise := FastNoiseLite.new()
	noise.frequency = 0.02
	for z in n:
		for x in n:
			var p00 := Vector3(x, noise.get_noise_2d(x, z) * 8.0, z)
			var p10 := Vector3(x + 1, noise.get_noise_2d(x + 1, z) * 8.0, z)
			var p01 := Vector3(x, noise.get_noise_2d(x, z + 1) * 8.0, z + 1)
			var p11 := Vector3(x + 1, noise.get_noise_2d(x + 1, z + 1) * 8.0, z + 1)
			for v in [p00, p01, p10, p10, p01, p11]:
				st.add_vertex(v / n * 20.0 - Vector3(10, 0, 10))
	st.index()
	st.generate_normals()
	return st.commit()

func _make_meshes() -> Array[Mesh]:
	var list: Array[Mesh] = []
	var s := SphereMesh.new(); s.radial_segments = 256; s.rings = 128; list.append(s)
	var t := TorusMesh.new(); t.rings = 160; t.ring_segments = 96; list.append(t)
	var c := CapsuleMesh.new(); c.radial_segments = 192; c.rings = 96; list.append(c)
	var cy := CylinderMesh.new(); cy.radial_segments = 200; cy.rings = 64; list.append(cy)
	var s2 := SphereMesh.new(); s2.radial_segments = 128; s2.rings = 64; list.append(s2)
	list.append(_make_heightfield(220))
	return list

func _ready() -> void:
	Engine.max_fps = 0 # Uncapped, so the frame time shows the real CPU cost.
	mode = _arg("mode", mode)
	budget = int(_arg("budget", str(budget)))
	view_budget = int(_arg("view-budget", str(view_budget)))
	threshold = float(_arg("threshold", str(threshold)))
	instance_count = int(_arg("instances", str(instance_count)))
	warmup = int(_arg("warmup", str(warmup)))
	frames = int(_arg("frames", str(frames)))
	shots_dir = _arg("shots", "")
	shot_every = int(_arg("shot-every", str(shot_every)))
	out_path = _arg("out", "")
	use_gpu = _arg("gpu", "0") == "1"
	gpu_culling = _arg("gpu-culling", "1") == "1"
	ProjectSettings.set_setting("rendering/bb_mesh/gpu", use_gpu)
	ProjectSettings.set_setting("rendering/bb_mesh/gpu_culling", gpu_culling)
	gpu_occlusion = _arg("gpu-occlusion", "0") != "0"
	# --gpu-occlusion=2: occlusion culling on, but every frame behaves as one without a depth pyramid (MSAA etc.).
	ProjectSettings.set_setting("rendering/bb_mesh/gpu_occlusion_plain_only", _arg("gpu-occlusion", "0") == "2")
	scene_kind = _arg("scene", "open")
	ProjectSettings.set_setting("rendering/bb_mesh/gpu_occlusion", gpu_occlusion)
	if view_budget > 0:
		ProjectSettings.set_setting("rendering/bb_mesh/view_triangle_budget", view_budget)

	var env := WorldEnvironment.new()
	env.environment = Environment.new()
	env.environment.background_mode = Environment.BG_COLOR
	env.environment.background_color = Color(0.5, 0.65, 0.85)
	add_child(env)
	var sun := DirectionalLight3D.new()
	sun.shadow_enabled = true
	sun.rotation_degrees = Vector3(-50, 30, 0)
	add_child(sun)
	cam = Camera3D.new()
	cam.far = 500.0
	add_child(cam)
	cam.current = true

	var meshes := _make_meshes()
	var data: Array = []
	if mode == "bbmesh":
		for m in meshes:
			data.append(BBMeshData.build_from_mesh(m, 0))
	var rng := RandomNumberGenerator.new()
	rng.seed = 12345
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.8, 0.75, 0.7)
	var total_tris := 0
	if scene_kind == "occluded":
		# Five overlapping wall slabs at z=-40, 60 m wide, 40 m tall: from the camera path nothing behind them is visible.
		var wall_mat := StandardMaterial3D.new()
		wall_mat.albedo_color = Color(0.4, 0.4, 0.45)
		for wx in 5:
			var wall := MeshInstance3D.new()
			var box := BoxMesh.new()
			box.size = Vector3(30, 40, 2)
			box.material = wall_mat
			wall.mesh = box
			wall.position = Vector3(-60 + wx * 30, 18, -40)
			add_child(wall)
	for i in instance_count:
		var k := i % meshes.size()
		if scene_kind == "occluded":
			# Compact meshes only: occlusion tests use the cluster bounding sphere, a big flat heightfield is too loose.
			k = i % (meshes.size() - 1)
		var pos := Vector3(rng.randf_range(-60, 60), rng.randf_range(0.0, 6.0), rng.randf_range(-250, 10))
		if scene_kind == "occluded":
			# All meshes sit in a block behind the walls (z -130 .. -90, so even the widest mesh stays behind the walls at z -40).
			pos = Vector3(rng.randf_range(-40, 40), rng.randf_range(0.0, 6.0), rng.randf_range(-130, -90))
		var scale := rng.randf_range(2.0, 6.0)
		if scene_kind == "heavy":
			# A deep, dense slab in front of the camera: many meshes per pixel, most of them hidden behind nearer ones.
			pos = Vector3(rng.randf_range(-45, 45), rng.randf_range(0.0, 14.0), rng.randf_range(-150, 0))
			scale = rng.randf_range(2.0, 4.0)
			k = i % (meshes.size() - 1)
		if scene_kind == "occluded":
			scale = rng.randf_range(1.5, 3.0)
		var node: Node3D
		if mode == "bbmesh":
			var b := BBMeshInstance.new()
			b.cluster_data = data[k]
			b.error_threshold_px = threshold
			b.triangle_budget = budget
			b.update_interval = 0.0
			b.material_override = mat
			gpu_cluster_instances.append(b)
			node = b
		else:
			var mi := MeshInstance3D.new()
			mi.mesh = meshes[k]
			mi.material_override = mat
			node = mi
		node.position = pos
		node.scale = Vector3.ONE * scale
		add_child(node)
		total_tris += meshes[k].surface_get_arrays(0)[Mesh.ARRAY_INDEX].size() / 3
	print("instances ", instance_count, " source triangles ", total_tris)
	vp_rid = get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(vp_rid, true)
	last_ticks = Time.get_ticks_usec()

func _process(_dt: float) -> void:
	var now := Time.get_ticks_usec()
	var t := float(frame) / float(maxi(frames + warmup, 1))
	# Camera path: forward through the field and back, deterministic per frame.
	var z := lerpf(20.0, -230.0, 0.5 - 0.5 * cos(t * TAU))
	cam.position = Vector3(sin(t * TAU * 2.0) * 25.0, 4.0 + 3.0 * sin(t * TAU * 3.0), z)
	cam.look_at(Vector3(0, 3, z - 30.0))
	if scene_kind == "heavy":
		cam.position = Vector3(sin(t * TAU * 2.0) * 20.0, 6.0 + 2.0 * sin(t * TAU * 3.0), 14.0)
		cam.look_at(Vector3(sin(t * TAU) * 15.0, 6, -80.0))
	elif scene_kind == "occluded":
		# Stay in front of the walls and sweep sideways so the hidden block keeps changing under the frustum.
		cam.position = Vector3(sin(t * TAU * 2.0) * 40.0, 4.0 + 3.0 * sin(t * TAU * 3.0), 10.0)
		cam.look_at(Vector3(sin(t * TAU) * 30.0, 6, -100.0))
	if frame > warmup:
		cpu_ms.append((now - last_ticks) / 1000.0)
		gpu_ms.append(RenderingServer.viewport_get_measured_render_time_gpu(vp_rid))
		prims.append(RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_PRIMITIVES_IN_FRAME))
		if mode == "bbmesh":
			view_tris.append(BBMeshInstance.get_view_triangle_count())
			sched_ms.append(BBMeshInstance.get_scheduler_time_ms())
		if shots_dir != "" and (frame - warmup) % shot_every == 0 and DisplayServer.get_name() != "headless":
			DirAccess.make_dir_recursive_absolute(shots_dir)
			get_viewport().get_texture().get_image().save_png("%s/f%05d.png" % [shots_dir, frame - warmup])
	last_ticks = now
	frame += 1
	if frame >= frames + warmup:
		_finish()

func _stat(a: Array[float]) -> Dictionary:
	if a.is_empty():
		return {}
	var s := a.duplicate()
	s.sort()
	var sum := 0.0
	for v in s:
		sum += v
	return {"mean": sum / s.size(), "p50": s[s.size() / 2], "p95": s[int(s.size() * 0.95)], "p99": s[int(s.size() * 0.99)], "max": s[s.size() - 1]}

# Older heads have get_gpu_triangle_count() without the set argument; only ask for sets A/B where it exists.
var tri_count_has_set_arg := false

func _detect_tri_count_signature() -> void:
	for m in ClassDB.class_get_method_list("BBMeshInstance", true):
		if m["name"] == "get_gpu_triangle_count":
			tri_count_has_set_arg = m["args"].size() > 0

func _finish() -> void:
	_detect_tri_count_signature()
	var gpu_triangles := 0
	var gpu_active := 0
	var gpu_draws := 0
	var tris_a := 0
	var tris_b := 0
	for b in gpu_cluster_instances:
		if b.is_gpu_active():
			gpu_active += 1
			if tri_count_has_set_arg:
				tris_a += int(b.call("get_gpu_triangle_count", 0)) # Dynamic call: heads without the set argument must still parse.
				tris_b += int(b.call("get_gpu_triangle_count", 2))
			gpu_draws += b.get_gpu_cluster_count() # Indirect draws of the last frame (runs of neighboring clusters count once).
			gpu_triangles += b.get_gpu_triangle_count() # Last frame's selection (stalls the GPU, once).
	var result := {
		"mode": mode, "budget": budget, "view_budget": view_budget, "threshold": threshold,
		"instances": instance_count, "frames_measured": cpu_ms.size(),
		"frame_ms": _stat(cpu_ms), "bbmesh_cpu_ms": _stat(sched_ms), "gpu_ms": _stat(gpu_ms), "primitives": _stat(prims), "bbmesh_selected_triangles": _stat(view_tris),
		"gpu": RenderingServer.get_video_adapter_name(), "gpu_path": use_gpu, "gpu_culling": gpu_culling, "gpu_occlusion": gpu_occlusion, "scene": scene_kind,
		"gpu_active_instances": gpu_active, "gpu_triangles_last_frame": gpu_triangles, "gpu_draws_last_frame": gpu_draws, "gpu_triangles_set_a": tris_a, "gpu_triangles_set_b": tris_b,
	}
	var text := JSON.stringify(result, "  ")
	print(text)
	if out_path != "":
		var f := FileAccess.open(out_path, FileAccess.WRITE)
		if f:
			f.store_string(text)
	get_tree().quit()
