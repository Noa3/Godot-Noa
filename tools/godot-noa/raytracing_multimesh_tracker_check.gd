# Dependency tracking check for merged MultiMeshes under path tracing (GodotN). Merged MultiMeshes of meshes WITHOUT an
# attribute buffer (no UV, color or custom stream) used to bind the merged attribute buffer as both read and write source in
# one compute list, which RD's tracker reports as "Tracker can't have more than one type of usage in the same compute list"
# (a missing barrier on real hardware). Builds MultiMeshes with instance colours of meshes with and without attributes, lets
# path tracing run, and fails if that error was logged. Needs a build with DEV_ENABLED (editor dev build), where RD reports it.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_multimesh_tracker_check.gd
extends SceneTree

class ErrorCounter extends Logger:
	var tracker_errors := 0
	var first := ""
	func _log_error(_function: String, _file: String, _line: int, _code: String, rationale: String, _editor_notify: bool, _error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		if rationale.contains("more than one type of usage") or _code.contains("more than one type of usage"):
			tracker_errors += 1
			if first.is_empty():
				first = rationale

var _frames := 0
var _ready_streak := 0
var _wait_start_msec := 0
var _last_wait_report := 0
var _since_ready := 0
var _counter := ErrorCounter.new()

func _arrays(with_uv: bool) -> Array:
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = PackedVector3Array([Vector3(-0.6, -0.6, 0), Vector3(0.6, -0.6, 0), Vector3(0.6, 0.6, 0), Vector3(-0.6, 0.6, 0)])
	arrays[Mesh.ARRAY_INDEX] = PackedInt32Array([0, 2, 1, 0, 3, 2])
	if with_uv:
		arrays[Mesh.ARRAY_TEX_UV] = PackedVector2Array([Vector2(0, 1), Vector2(1, 1), Vector2(1, 0), Vector2(0, 0)])
	return arrays

func _add_multimesh(with_uv: bool, use_colors: bool, y: float) -> void:
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, _arrays(with_uv))
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.vertex_color_use_as_albedo = use_colors
	mesh.surface_set_material(0, m)
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_colors = use_colors
	mm.mesh = mesh
	mm.instance_count = 3
	for i in 3:
		mm.set_instance_transform(i, Transform3D(Basis(), Vector3(-3.0 + 3.0 * i, y, 0)))
		if use_colors:
			mm.set_instance_color(i, Color(1, 0.5, 0))
	var node := MultiMeshInstance3D.new()
	node.multimesh = mm
	root.add_child(node)

func _initialize() -> void:
	OS.add_logger(_counter)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 1.5, 12)
	root.add_child(cam)
	_add_multimesh(false, true, 0.0) # No attribute buffer, instance colours.
	_add_multimesh(false, false, 2.0) # No attribute buffer, no instance data.
	_add_multimesh(true, true, 4.0) # With UVs, instance colours.
	var we := WorldEnvironment.new()
	we.environment = Environment.new()
	root.add_child(we)

func _process(_d: float) -> bool:
	if _frames == 0:
		RenderingServer.set_raytracing_mode(2)
	_frames += 1
	if RenderingServer.get_rendering_not_ready_reasons() != 0 or RenderingServer.get_raytracing_pending_shader_count() != 0:
		_ready_streak = 0
		# A cold shader cache can take minutes: wait by time (frames are fast while compiling).
		if _wait_start_msec == 0:
			_wait_start_msec = Time.get_ticks_msec()
		var waited_s := (Time.get_ticks_msec() - _wait_start_msec) / 1000
		if waited_s > 900:
			print("FAIL: ray tracing shaders were still compiling after 900 s")
			quit(1)
			return false
		if waited_s / 15 > _last_wait_report:
			_last_wait_report = waited_s / 15
			print("waiting for ray tracing shaders to compile (%d s) ..." % waited_s)
		return false
	_ready_streak += 1
	if _ready_streak < 20:
		return false
	_since_ready += 1
	if _since_ready < 60:
		return false
	print("%s: %d tracker errors for merged MultiMeshes%s" % ["PASS" if _counter.tracker_errors == 0 else "FAIL", _counter.tracker_errors, "" if _counter.first.is_empty() else " (first: " + _counter.first + ")"])
	quit()
	return false
