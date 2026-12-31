extends Node3D
# Safety net of the asynchronous shader compilation (PR 1045). debug_stall_compile makes the compile of every surface "never
# finish", so the instance stays a placeholder until the safety net fires after timeout_seconds (3) of RENDERED time.
# Run 1 (default): the net fires after about 3 s of drawn frames, pending goes to 0.
# Run 2 (--pause): the renderer is switched off for 8 s (like a covered window). The pause must not count: after the pause
# the instance still waits, and it only falls back after about 3 s of drawn frames (the first frame after the pause counts 0.5 s).

var t0 := 0
var phase := 0
var pause_mode := false
var resume_ms := 0
var failed := false

func _ready() -> void:
	pause_mode = "--pause" in OS.get_cmdline_user_args()
	var camera := Camera3D.new()
	camera.position = Vector3(0, 0, 3)
	add_child(camera)
	var light := DirectionalLight3D.new()
	add_child(light)
	var mesh := MeshInstance3D.new()
	mesh.mesh = BoxMesh.new()
	var shader := Shader.new()
	shader.code = "shader_type spatial;\nvoid fragment() { ALBEDO = vec3(0.2, 0.6, 0.9); }\n"
	var mat := ShaderMaterial.new()
	mat.shader = shader
	mesh.material_override = mat
	add_child(mesh)
	t0 = Time.get_ticks_msec()

func _check(ok: bool, what: String) -> void:
	if ok:
		print("PASS ", what)
	else:
		print("FAIL ", what)
		failed = true

func _finish() -> void:
	print("DONE")
	get_tree().quit(1 if failed else 0)

func _process(_delta: float) -> void:
	var t := Time.get_ticks_msec() - t0
	var pending := RenderingServer.get_pending_shader_compilations()
	if t > 60000:
		_check(false, "timeout, pending is still %d" % pending)
		_finish()
		return
	match phase:
		0:
			# Wait until the instance was seen by the renderer.
			if pending > 0:
				print("pending=%d after %d ms: %s" % [pending, t, RenderingServer.get_pending_shader_info()])
				_check(RenderingServer.get_pending_shader_info().size() == pending, "get_pending_shader_info lists every pending instance")
				if pause_mode:
					RenderingServer.render_loop_enabled = false
					phase = 1
					resume_ms = t + 8000
				else:
					phase = 2
					resume_ms = t
			elif t > 10000:
				_check(false, "the instance never became pending")
				_finish()
		1:
			if t >= resume_ms:
				RenderingServer.render_loop_enabled = true
				print("renderer on again after %d ms pause, pending=%d" % [8000, pending])
				resume_ms = t
				phase = 3
		3:
			# The first drawn frames after the pause: the pause does not count, so the instance is still waiting.
			if t - resume_ms > 1000:
				_check(pending > 0, "still pending 1 s after the pause (the pause did not count)")
				phase = 2
		2:
			if pending == 0:
				var waited := t - resume_ms
				print("pending reached 0 after %d ms of drawing" % waited)
				_check(waited >= 1800, "did not fall back before the limit (waited %d ms)" % waited)
				_check(waited < 20000, "fell back at the limit")
				_finish()
