extends Node
# Measures what happens when a scene with many new shaders appears.
# Arguments after "--": mode=lazy|warm   frames=N
# lazy: the scene is simply added. warm: a ShaderWarmup runs first (the time it takes is reported), then the scene is added.
# Prints one line "RESULT ..." and quits.

var mode := "lazy"
var skip := false
var trace_path := ""
var frames := 90
var frame_times: Array[float] = []
var level: Node
var last_usec := 0
var phase := "idle"
var t_start := 0

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("mode="): mode = a.substr(5)
		if a.begins_with("frames="): frames = int(a.substr(7))
		if a == "skip=1": skip = true
		if a.begins_with("trace="): trace_path = a.substr(6)
	t_start = Time.get_ticks_usec()
	if mode == "warm":
		var w := ShaderWarmup.new()
		w.warm_up_paths = ["res://level.tscn"]
		w.skip_when_cached = skip
		w.finished.connect(_on_warm_done.bind(w))
		add_child(w)
		phase = "warming"
	elif mode == "record":
		# Record the surfaces that a script creates at run time (nothing of them is in a scene file).
		PSOTrace.start_recording()
		_add_runtime_objects()
		phase = "record"
	elif mode == "trace" or mode == "notrace":
		if mode == "trace":
			var w2 := ShaderWarmup.new()
			w2.warm_up_paths = [trace_path]
			w2.finished.connect(func(s):
				print("WARMUP seconds=", (Time.get_ticks_usec() - t_start) / 1e6, " comp=", _comp())
				_add_runtime_objects()
				phase = "measure"
				last_usec = Time.get_ticks_usec())
			add_child(w2)
		else:
			_add_runtime_objects()
			phase = "measure"
			last_usec = Time.get_ticks_usec()
	elif mode == "screen":
		# The ready-made screen: it must open the next scene by itself.
		var screen := ShaderWarmupScreen.new()
		screen.warm_up_paths = ["res://level.tscn"]
		screen.next_scene = "res://level_marker.tscn"
		add_child(screen)
		phase = "screen"
	elif mode == "res":
		# Resources handed over directly: 2D shader, particle material, sky, fog, mesh.
		var w := ShaderWarmup.new()
		var sh := Shader.new()
		sh.code = "shader_type canvas_item; void fragment() { COLOR = vec4(UV, 0.5, 1.0); }"
		var m2 := ShaderMaterial.new(); m2.shader = sh
		w.warm_up_resource(m2)
		w.warm_up_resource(ParticleProcessMaterial.new())
		var sky_sh := Shader.new()
		sky_sh.code = "shader_type sky; void sky() { COLOR = vec3(0.2, 0.4, 0.8); }"
		var sky_m := ShaderMaterial.new(); sky_m.shader = sky_sh
		w.warm_up_resource(sky_m)
		w.warm_up_resource(StandardMaterial3D.new())
		w.warm_up_resource(BoxMesh.new())
		w.finished.connect(func(s): print("RES finished skipped=", s, " progress=", w.get_progress(), " comp=", _comp()); get_tree().quit())
		add_child(w)
		phase = "res"
	else:
		_add_level()

func _on_warm_done(skipped: bool, w: ShaderWarmup) -> void:
	print("WARMUP seconds=", (Time.get_ticks_usec() - t_start) / 1e6, " skipped=", skipped, " comp=", _comp())
	_add_level()

func _comp() -> String:
	var rs := RenderingServer
	return "canvas=%d mesh=%d surface=%d draw=%d spec=%d" % [
		rs.get_rendering_info(RenderingServer.RENDERING_INFO_PIPELINE_COMPILATIONS_CANVAS),
		rs.get_rendering_info(RenderingServer.RENDERING_INFO_PIPELINE_COMPILATIONS_MESH),
		rs.get_rendering_info(RenderingServer.RENDERING_INFO_PIPELINE_COMPILATIONS_SURFACE),
		rs.get_rendering_info(RenderingServer.RENDERING_INFO_PIPELINE_COMPILATIONS_DRAW),
		rs.get_rendering_info(RenderingServer.RENDERING_INFO_PIPELINE_COMPILATIONS_SPECIALIZATION)]

func _add_level() -> void:
	var t0 := Time.get_ticks_usec()
	level = (load("res://level.tscn") as PackedScene).instantiate()
	add_child(level)
	print("LEVEL add_ms=", (Time.get_ticks_usec() - t0) / 1000.0)
	phase = "measure"
	last_usec = Time.get_ticks_usec()

func _process(_d: float) -> void:
	if phase == "record":
		record_frames += 1
		if record_frames == 10:
			PSOTrace.save(trace_path, false)
			print("RECORDED surfaces=", PSOTrace.get_recorded_surface_count(), " info=", PSOTrace.get_info(trace_path))
			get_tree().quit()
		return
	if phase != "measure":
		return
	var now := Time.get_ticks_usec()
	frame_times.append((now - last_usec) / 1000.0)
	last_usec = now
	if frame_times.size() >= frames:
		var sorted := frame_times.duplicate()
		sorted.sort()
		var first10: Array = frame_times.slice(0, 10)
		var worst: float = sorted[sorted.size() - 1]
		var over := 0
		for f in frame_times:
			if f > 100.0: over += 1
		var sum := 0.0
		for f in frame_times: sum += f
		print("RESULT mode=", mode, " worst_ms=", snappedf(worst, 0.1), " median_ms=", snappedf(sorted[sorted.size() / 2], 0.1), " frames_over_100ms=", over, " first10_max_ms=", snappedf(first10.max(), 0.1), " total_s=", snappedf(sum / 1000.0, 0.01), " comp=", _comp())
		get_tree().quit()

func _enter_tree() -> void:
	pass

var record_frames := 0

func _add_runtime_objects() -> void:
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 4)
	add_child(cam)
	cam.make_current()
	var sun := DirectionalLight3D.new()
	add_child(sun)
	for i in 8:
		var sh := Shader.new()
		sh.code = "shader_type spatial;\nuniform vec4 c : source_color = vec4(%f, 0.5, 0.2, 1.0);\nvoid fragment() { float n = 0.0; for (int k = 0; k < %d; k++) { n += sin(float(k) + UV.x * %d.0); } ALBEDO = c.rgb * (0.5 + 0.05 * n); %s}" % [i / 8.0, 10 + i * 6, i + 2, ["", "METALLIC = 0.7;", "RIM = 0.4;", "CLEARCOAT = 0.5;", "ROUGHNESS = 0.2;", "", "ANISOTROPY = 0.5;", "SSS_STRENGTH = 0.4;"][i]]
		var m := ShaderMaterial.new()
		m.shader = sh
		var mesh: Mesh
		match i % 4:
			0: mesh = SphereMesh.new()
			1: mesh = BoxMesh.new()
			2:
				var arr := []
				arr.resize(Mesh.ARRAY_MAX)
				arr[Mesh.ARRAY_VERTEX] = PackedVector3Array([Vector3(-1, -1, 0), Vector3(1, -1, 0), Vector3(0, 1, 0)])
				arr[Mesh.ARRAY_COLOR] = PackedColorArray([Color.RED, Color.GREEN, Color.BLUE])
				arr[Mesh.ARRAY_TEX_UV] = PackedVector2Array([Vector2(0, 0), Vector2(1, 0), Vector2(0.5, 1)])
				var am := ArrayMesh.new()
				am.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr)
				mesh = am
			3: mesh = CapsuleMesh.new()
		var mi := MeshInstance3D.new()
		mi.mesh = mesh
		mi.material_override = m
		mi.position = Vector3((i % 4) * 1.2 - 1.8, floorf(i / 4.0) * 1.2 - 0.6, 0)
		mi.scale = Vector3.ONE * 0.5
		add_child(mi)
