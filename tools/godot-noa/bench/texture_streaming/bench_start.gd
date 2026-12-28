extends SceneTree

# Time to first frame and time until the textures are sharp, for loading 24 streamed 2048x2048 textures.
# The mode comes from override.cfg (see run_start.sh): off = streaming off (everything loaded in full),
# streaming = fixed first level (max_lod 3), small = start with small mips (128 px).
# Prints one line: START mode=... load_ms=... first_frame_ms=... sharp_ms=... streamed_mb=... stats

const COUNT := 24

var _t0 := 0
var _t_loaded := 0
var _frame := 0
var _first_frame_ms := -1.0
var _sharp_ms := -1.0
var _has_streaming := false


func _initialize() -> void:
	_t0 = Time.get_ticks_usec()
	_has_streaming = Engine.has_singleton("TextureStreaming") and ProjectSettings.get_setting("rendering/textures/streaming/enabled", false)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 2.6)
	root.add_child(cam)
	for i in COUNT:
		var mat := StandardMaterial3D.new()
		mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		mat.albedo_texture = load("res://tex/t%d.png" % i)
		var quad := QuadMesh.new()
		quad.material = mat
		quad.size = Vector2(1.0, 1.0)
		var m := MeshInstance3D.new()
		m.mesh = quad
		m.position = Vector3((i % 6) * 1.02 - 2.55, (i / 6) * 1.02 - 1.53, 0)
		root.add_child(m)
	_t_loaded = Time.get_ticks_usec()
	if _has_streaming:
		TextureStreaming.reset_load_stats()
		TextureStreaming.visible_sharp.connect(_on_sharp, CONNECT_ONE_SHOT)


func _on_sharp() -> void:
	_sharp_ms = (Time.get_ticks_usec() - _t_loaded) / 1000.0


func _process(_delta: float) -> bool:
	_frame += 1
	if _frame == 1:
		_first_frame_ms = (Time.get_ticks_usec() - _t0) / 1000.0
	var done := (not _has_streaming and _frame >= 5) or (_has_streaming and (_sharp_ms >= 0.0 or _frame >= 1500))
	if done:
		var mb := 0.0
		var stats := {}
		if _has_streaming:
			mb = TextureStreaming.get_memory_budget_bytes_used() / 1048576.0
			stats = TextureStreaming.get_load_stats()
		print("START mode=", ProjectSettings.get_setting("rendering/textures/streaming/enabled", false), "/", ProjectSettings.get_setting("rendering/textures/streaming/start_small/enabled", false),
			" load_ms=", (_t_loaded - _t0) / 1000.0, " first_frame_ms=", _first_frame_ms, " sharp_ms=", _sharp_ms,
			" frames=", _frame, " streamed_mb=", snappedf(mb, 0.1), " stats=", stats)
		quit()
	return false
