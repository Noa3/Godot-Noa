extends Node3D
# Level of the test: 30 boxes with 5 different shaders, so the first frames need many pipelines (a software renderer needs seconds for each). It watches the loading screen
# (ShaderWarmupScreen), which stays on top in the CanvasLayer "ShaderWarmupHold" while the level already runs.
# User args: --stall (compile that never ends: the hold must end by its time limit), --pause (no frames are drawn for the
# first seconds, like a covered window: the hold must end by its time limit as well), --fast (with --stall: a tiny window, so many more than
# 300 frames are drawn before the time limit; a frame limit instead of a time limit would end the hold too early).

var stall := false
var pause := false
var fast := false
var t0 := 0
var frames := 0
var hold_seen_at_ready := false
var max_pending_under_hold := 0
var frames_under_hold := 0
var hold_gone_at := -1
var pending_at_hold_end := -1
var failed := false

func _check(ok: bool, what: String) -> void:
	print(("PASS " if ok else "FAIL ") + what)
	if not ok:
		failed = true

func _hold() -> Node:
	return get_tree().root.get_node_or_null("ShaderWarmupHold")

func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	stall = "--stall" in args
	pause = "--pause" in args
	fast = "--fast" in args
	t0 = Time.get_ticks_msec()
	hold_seen_at_ready = _hold() != null
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 12)
	add_child(cam)
	add_child(DirectionalLight3D.new())
	var materials: Array[ShaderMaterial] = []
	for k in 5:
		var sh := Shader.new()
		sh.code = "shader_type spatial;\nvoid fragment() { ALBEDO = vec3(%f, 0.5, 0.2); ROUGHNESS = %f; }\n" % [k / 5.0, 0.1 + k * 0.1]
		var mat := ShaderMaterial.new()
		mat.shader = sh
		materials.append(mat)
	for i in 30:
		var m := MeshInstance3D.new()
		m.mesh = BoxMesh.new()
		m.material_override = materials[i % 5]
		m.position = Vector3((i % 6) * 2.0 - 5.0, (i / 6) * 2.0 - 4.0, 0)
		add_child(m)
	print("level ready, hold present: ", hold_seen_at_ready, ", pending: ", RenderingServer.get_pending_shader_compilations())
	if pause:
		RenderingServer.render_loop_enabled = false

func _process(_delta: float) -> void:
	frames += 1
	var t := Time.get_ticks_msec() - t0
	var pending := RenderingServer.get_pending_shader_compilations()
	if _hold() != null:
		frames_under_hold += 1
		max_pending_under_hold = max(max_pending_under_hold, pending)
	elif hold_gone_at < 0:
		hold_gone_at = t
		pending_at_hold_end = pending
		print("hold gone after %d ms, pending=%d, level frames under the hold=%d, max pending seen under the hold=%d" % [t, pending, frames_under_hold, max_pending_under_hold])
		if pause:
			RenderingServer.render_loop_enabled = true
	if hold_gone_at >= 0 and t > hold_gone_at + 1500:
		_finish()
	elif t > 70000:
		_check(false, "the hold never ended (hang)")
		_finish()

func _finish() -> void:
	_check(hold_seen_at_ready, "the screen is already on top when the level's _ready runs")
	_check(frames_under_hold >= 1, "the level's _process runs under the screen (%d frames)" % frames_under_hold)
	if fast:
		_check(frames_under_hold > 300, "the test is meaningful: more than 300 frames passed under the screen (%d)" % frames_under_hold)
	if stall or pause:
		_check(hold_gone_at >= 2500 and hold_gone_at <= 8000, "the hold ends by its time limit (%d ms)" % hold_gone_at)
	else:
		_check(hold_gone_at >= 0, "the hold ends")
		_check(pending_at_hold_end == 0, "no placeholder is pending when the screen goes (%d)" % pending_at_hold_end)
		_check(max_pending_under_hold > 0, "the test is meaningful: objects were pending under the screen (%d)" % max_pending_under_hold)
		# The test gives the hold a long time limit, so it ends by readiness (a slow software renderer needs seconds per frame).
		_check(hold_gone_at < 60000, "ended before the time limit (%d ms)" % hold_gone_at)
	print("DONE")
	get_tree().quit(1 if failed else 0)
