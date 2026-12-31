extends Node
# GPU benchmark driver (needs a window and a GPU, no --headless). Run through run_gpu.py, or:
#   godot --path <this dir> --rendering-driver vulkan -- scenario=meshes_3d n=5000
# Prints "RESULT <scenario> {json}". Frame times are real time, VSync is off.

var scenario := "sprites_2d"
var n := 10000
var warmup := 90
var frames := 300
var rate := 50
var _frame := 0
var _t_start := 0
var _t_last := 0
var _times: PackedFloat64Array = PackedFloat64Array()
var _first_frames_max := 0.0
var _cpu_ms := 0.0
var _gpu_ms := 0.0
var _draw_calls := 0
var _nodes: Array = []
var _root2d: Node2D
var _root3d: Node3D
var _tex: ImageTexture
var _churn_head := 0
var _extra := {}
var _vp_rid: RID
var _mem_before := {}


func _ready() -> void:
	for arg in OS.get_cmdline_user_args():
		var kv := arg.split("=")
		if kv.size() == 2:
			match kv[0]:
				"scenario": scenario = kv[1]
				"n": n = int(kv[1])
				"frames": frames = int(kv[1])
				"warmup": warmup = int(kv[1])
				"rate": rate = int(kv[1])
	_root2d = Node2D.new()
	_root3d = Node3D.new()
	add_child(_root2d)
	add_child(_root3d)
	var img := Image.create(64, 64, true, Image.FORMAT_RGBA8)
	for y in 64:
		for x in 64:
			img.set_pixel(x, y, Color((x ^ y) / 64.0, x / 64.0, y / 64.0))
	img.generate_mipmaps()
	_tex = ImageTexture.create_from_image(img)
	_vp_rid = get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(_vp_rid, true)
	_mem_before = _mem()
	call("_setup_" + scenario)
	_t_start = Time.get_ticks_usec()
	_t_last = _t_start


func _mem() -> Dictionary:
	return {
		"video_mb": Performance.get_monitor(Performance.RENDER_VIDEO_MEM_USED) / 1048576.0,
		"texture_mb": Performance.get_monitor(Performance.RENDER_TEXTURE_MEM_USED) / 1048576.0,
		"buffer_mb": Performance.get_monitor(Performance.RENDER_BUFFER_MEM_USED) / 1048576.0,
	}


func _cam3d() -> void:
	var cam := Camera3D.new()
	cam.position = Vector3(0, 40, 90)
	cam.look_at_from_position(cam.position, Vector3(0, 0, 0))
	_root3d.add_child(cam)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	_root3d.add_child(sun)


func _grid3(i: int, spacing: float) -> Vector3:
	var side := int(ceil(pow(n, 1.0 / 3.0)))
	return Vector3(i % side, (i / side) % side, i / (side * side)) * spacing - Vector3(side, side, side) * spacing * 0.5


func _setup_sprites_2d() -> void:
	for i in n:
		var s := Sprite2D.new()
		s.texture = _tex
		s.position = Vector2(i % 200, i / 200) * 6.0
		_root2d.add_child(s)


func _setup_sprites_2d_moving() -> void:
	_setup_sprites_2d()
	_nodes = _root2d.get_children()


# Spawner in 2D: shows the cost of the canvas item list when sprites are added and freed every frame.
func _setup_sprites_2d_churn() -> void:
	_setup_sprites_2d()
	_nodes = _root2d.get_children()


# Textures at runtime: uncompressed vs. VRAM compressed (what an export option would change).
func _setup_textures_uncompressed() -> void:
	_textures(false)


func _setup_textures_bptc() -> void:
	_textures(true)


func _textures(p_compress: bool) -> void:
	var count := int(max(1, n))
	for i in count:
		var img := Image.create(2048, 2048, false, Image.FORMAT_RGBA8)
		img.fill(Color(randf(), randf(), randf()))
		img.generate_mipmaps()
		if p_compress:
			img.compress(Image.COMPRESS_BPTC, Image.COMPRESS_SOURCE_GENERIC)
		var t := ImageTexture.create_from_image(img)
		var s := Sprite2D.new()
		s.texture = t
		s.scale = Vector2(0.05, 0.05)
		s.position = Vector2(i * 10, 10)
		_root2d.add_child(s)


func _setup_meshes_3d() -> void:
	_cam3d()
	var mesh := SphereMesh.new()
	mesh.radius = 0.4
	mesh.height = 0.8
	mesh.radial_segments = 16
	mesh.rings = 8
	var mat := StandardMaterial3D.new()
	mat.albedo_texture = _tex
	for i in n:
		var m := MeshInstance3D.new()
		m.mesh = mesh
		m.material_override = mat
		m.position = _grid3(i, 1.5)
		_root3d.add_child(m)


func _setup_meshes_3d_moving() -> void:
	_setup_meshes_3d()
	for c in _root3d.get_children():
		if c is MeshInstance3D:
			_nodes.append(c)


func _setup_meshes_3d_materials() -> void:
	_cam3d()
	var mesh := SphereMesh.new()
	mesh.radius = 0.4
	mesh.height = 0.8
	for i in n:
		var m := MeshInstance3D.new()
		m.mesh = mesh
		var mat := StandardMaterial3D.new()
		mat.albedo_color = Color.from_hsv(randf(), 0.6, 0.9)
		mat.roughness = randf()
		m.material_override = mat
		m.position = _grid3(i, 1.5)
		_root3d.add_child(m)


func _setup_multimesh_3d() -> void:
	_cam3d()
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	var mesh := SphereMesh.new()
	mesh.radius = 0.4
	mesh.height = 0.8
	mm.mesh = mesh
	mm.instance_count = n
	for i in n:
		mm.set_instance_transform(i, Transform3D(Basis(), _grid3(i, 1.5)))
	var inst := MultiMeshInstance3D.new()
	inst.multimesh = mm
	_root3d.add_child(inst)


func _setup_shadows_3d() -> void:
	_setup_meshes_3d()
	for i in 8:
		var l := OmniLight3D.new()
		l.shadow_enabled = true
		l.omni_range = 40.0
		l.position = Vector3(cos(i) * 30.0, 10, sin(i) * 30.0)
		_root3d.add_child(l)
	for c in _root3d.get_children():
		if c is DirectionalLight3D:
			c.shadow_enabled = true


func _process(_delta: float) -> void:
	_frame += 1
	var now := Time.get_ticks_usec()
	var dt := (now - _t_last) / 1000.0
	_t_last = now
	if _frame <= warmup:
		_first_frames_max = max(_first_frames_max, dt)
	match scenario:
		"sprites_2d_moving":
			var t := _frame * 0.02
			for i in _nodes.size():
				_nodes[i].position.y += sin(t + i) * 0.1
		"meshes_3d_moving":
			var t := _frame * 0.02
			for i in _nodes.size():
				_nodes[i].position.y += sin(t + i) * 0.02
		"sprites_2d_churn":
			for k in rate:
				var slot := _churn_head
				_churn_head = (_churn_head + 1) % _nodes.size()
				_nodes[slot].free()
				var s := Sprite2D.new()
				s.texture = _tex
				s.position = Vector2(slot % 200, slot / 200) * 6.0
				_root2d.add_child(s)
				_nodes[slot] = s
	if _frame > warmup:
		_times.append(dt)
		_cpu_ms += RenderingServer.viewport_get_measured_render_time_cpu(_vp_rid)
		_gpu_ms += RenderingServer.viewport_get_measured_render_time_gpu(_vp_rid)
		_draw_calls += int(Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME))
	if _frame >= warmup + frames:
		_finish()


func _finish() -> void:
	var sorted := _times.duplicate()
	sorted.sort()
	var total := 0.0
	for t in _times:
		total += t
	var m := float(_times.size())
	var mem := _mem()
	var res := {
		"n": n,
		"frame_ms_avg": snappedf(total / m, 0.001),
		"frame_ms_p99": snappedf(sorted[int(m * 0.99)], 0.001),
		"hitch_max_warmup_ms": snappedf(_first_frames_max, 0.1),
		"render_cpu_ms": snappedf(_cpu_ms / m, 0.001),
		"render_gpu_ms": snappedf(_gpu_ms / m, 0.001),
		"draw_calls": int(_draw_calls / m),
		"video_mb": snappedf(mem["video_mb"], 0.1),
		"texture_mb": snappedf(mem["texture_mb"], 0.1),
		"buffer_mb": snappedf(mem["buffer_mb"], 0.1),
		"video_mb_added": snappedf(mem["video_mb"] - _mem_before["video_mb"], 0.1),
		"rss_mb": snappedf(_rss_mb(), 0.1),
		"gpu": RenderingServer.get_video_adapter_name(),
		"driver": RenderingServer.get_current_rendering_driver_name(),
	}
	print("RESULT ", scenario, " ", JSON.stringify(res))
	get_tree().quit()


func _rss_mb() -> float:
	var f := FileAccess.open("/proc/self/status", FileAccess.READ)
	if f == null:
		return -1.0
	while not f.eof_reached():
		var line := f.get_line()
		if line.begins_with("VmRSS:"):
			return float(line.split(" ", false)[1]) / 1024.0
	return -1.0
