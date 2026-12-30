extends Node
# Measures what happens when a scene with many new shaders appears.
# Arguments after "--": mode=lazy|warm|empty|env|screen|res|record|trace|notrace   frames=N
# async=0|1|2 sets the shader compile mode (0 wait, 1 hide, 2 placeholder), nosss=1 leaves out the subsurface/toon shaders.
# In the asynchronous modes the run lasts until RenderingServer.get_pending_shader_compilations() is 0 and prints ASYNC and LUM lines.
# lazy: the scene is simply added. warm: a ShaderWarmup runs first (the time it takes is reported), then the scene is added.
# Prints one line "RESULT ..." and quits.

var mode := "lazy"
var skip := false
var trace_path := ""
var frames := 90
var no_sss := false # Remove the subsurface scattering shader, it makes the engine enable a whole extra shader group at run time.
var async_mode := 0 # 0 wait, 1 hide, 2 placeholder (RenderingServer.set_shader_compile_mode)
var pending_max := 0
var ready_usec := -1
var lum_log: Array[float] = []
var frame_times: Array[float] = []
var level: Node
var last_usec := 0
var phase := "idle"
var t_start := 0

func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	if OS.has_feature("web"):
		# In a browser the arguments come from the address (?mode=lazy&async=1).
		var query = JavaScriptBridge.eval("location.search.substring(1)")
		if query is String and query != "":
			args = query.split("&")
	for a in args:
		if a.begins_with("mode="): mode = a.substr(5)
		if a.begins_with("frames="): frames = int(a.substr(7))
		if a == "skip=1": skip = true
		if a.begins_with("trace="): trace_path = a.substr(6)
		if a.begins_with("async="): async_mode = int(a.substr(6))
		if a == "nosss=1": no_sss = true
	if RenderingServer.has_method("set_shader_compile_mode"):
		RenderingServer.set_shader_compile_mode(async_mode + 1)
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
	elif mode == "env":
		# No surfaces, but the environment effects, shadows and particles of the level: what engine shaders cost on their own.
		var cam2 := Camera3D.new()
		cam2.position = Vector3(0, 0, 4)
		add_child(cam2)
		cam2.make_current()
		var sun := DirectionalLight3D.new()
		sun.shadow_enabled = true
		add_child(sun)
		var omni := OmniLight3D.new()
		omni.shadow_enabled = true
		add_child(omni)
		var particles := GPUParticles3D.new()
		particles.process_material = ParticleProcessMaterial.new()
		particles.draw_pass_1 = QuadMesh.new()
		particles.amount = 16
		particles.position = Vector3(0, 0, -4)
		add_child(particles)
		var we := WorldEnvironment.new()
		var env := Environment.new()
		env.background_mode = Environment.BG_COLOR
		env.glow_enabled = true
		env.ssao_enabled = true
		env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
		we.environment = env
		add_child(we)
		phase = "measure"
		last_usec = Time.get_ticks_usec()
	elif mode == "canvas":
		# 2D: many different canvas item shaders on the first frame (what a 2D game or a web export shows when it starts).
		for i in 24:
			var csh := Shader.new()
			csh.code = "shader_type canvas_item;\nvoid fragment() { float n = 0.0; for (int k = 0; k < %d; k++) { n += sin(float(k) + UV.x * %d.0); } COLOR = vec4(vec3(%f, UV.y, 0.5 + 0.02 * n), 1.0); }" % [8 + i * 3, i + 2, i / 24.0]
			var cm := ShaderMaterial.new()
			cm.shader = csh
			var cr := ColorRect.new()
			cr.material = cm
			cr.position = Vector2((i % 6) * 52, floorf(i / 6.0) * 44)
			cr.size = Vector2(48, 40)
			add_child(cr)
		phase = "measure"
		last_usec = Time.get_ticks_usec()
	elif mode == "empty":
		# Only a camera and a light: what the first frame costs without any scene shaders.
		var cam := Camera3D.new()
		cam.position = Vector3(0, 0, 4)
		add_child(cam)
		cam.make_current()
		add_child(DirectionalLight3D.new())
		phase = "measure"
		last_usec = Time.get_ticks_usec()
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
	if no_sss:
		_strip_sss(level)
	add_child(level)
	print("LEVEL add_ms=", (Time.get_ticks_usec() - t0) / 1000.0)
	phase = "measure"
	last_usec = Time.get_ticks_usec()

func _strip_sss(n: Node) -> void:
	if n is MeshInstance3D:
		var m := (n as MeshInstance3D).material_override
		if m is ShaderMaterial and m.shader and m.shader.code.contains("SSS_STRENGTH"):
			m.shader.code = m.shader.code.replace("render_mode specular_toon;", "").replace("SSS_STRENGTH = 0.3;", "").replace("SSS_STRENGTH = 0.4;", "")
		elif m is StandardMaterial3D and m.subsurf_scatter_enabled:
			m.subsurf_scatter_enabled = false
	for c in n.get_children():
		_strip_sss(c)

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
	var pending: int = RenderingServer.get_pending_shader_compilations() if RenderingServer.has_method("get_pending_shader_compilations") else 0
	pending_max = maxi(pending_max, pending)
	if ready_usec < 0 and frame_times.size() > 2 and pending == 0:
		ready_usec = now - t_start
	if true:
		var img := get_viewport().get_texture().get_image()
		img.resize(32, 18, Image.INTERPOLATE_NEAREST)
		var lum := 0.0
		for y in 18:
			for x in 32:
				lum += img.get_pixel(x, y).get_luminance()
		lum_log.append(snappedf(lum / 576.0, 0.001))
	# In asynchronous modes keep going until everything is ready (or 170 s passed).
	var enough := frame_times.size() >= frames
	if async_mode > 0 and pending > 0 and (now - t_start) < 170000000:
		enough = false
	if enough:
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
		var drops := 0
		for i in range(2, lum_log.size()):
			if lum_log[i] < lum_log[i - 1] - 0.002:
				drops += 1
		print("ASYNC mode=", async_mode, " pending_max=", pending_max, " ready_after_s=", snappedf(ready_usec / 1e6, 0.01), " frames=", frame_times.size(), " final_lum=", lum_log[lum_log.size() - 1], " brightness_drops=", drops)
		if async_mode > 0:
			print("LUM ", lum_log)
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
