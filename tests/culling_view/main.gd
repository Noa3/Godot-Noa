extends Node3D

# Builds a scene with one object for every reason of the culling view and checks what CullingView counts.
# Prints "RESULT: PASS" or "RESULT: FAIL <reason>" and exits with 0 or 1. Works with every renderer (not headless).
# User arguments (after "--"):
#   --out=<name>  save <name>_boxes.png, <name>_frozen.png and <name>_depth.png

var frames := 0
var failures: PackedStringArray = []
var out_prefix := ""
var cam: Camera3D
var mesh_count := 0
var hidden_room: MeshInstance3D
var stage := 0
var before_freeze := {}


func _check(cond: bool, message: String) -> void:
	if not cond:
		failures.append(message)


func _box(pos: Vector3, size := 1.0, color := Color.WHITE) -> MeshInstance3D:
	var mi := MeshInstance3D.new()
	var mesh := BoxMesh.new()
	mesh.size = Vector3.ONE * size
	mi.mesh = mesh
	var mat := StandardMaterial3D.new()
	mat.albedo_color = color
	mi.material_override = mat
	mi.position = pos
	add_child(mi)
	mesh_count += 1
	return mi


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out_prefix = a.substr(6)
	_check(OS.is_debug_build(), "needs a debug build")
	cam = Camera3D.new()
	cam.far = 100.0
	cam.cull_mask = 1
	add_child(cam)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	add_child(sun)
	var env := WorldEnvironment.new()
	env.environment = Environment.new()
	env.environment.background_mode = Environment.BG_COLOR
	env.environment.background_color = Color(0.1, 0.1, 0.12)
	add_child(env)
	get_viewport().use_occlusion_culling = true

	# One object for every reason, and one that is drawn.
	_box(Vector3(8, 0, -12), 1.0, Color.GREEN) # drawn
	_box(Vector3(0, 0, -200), 1.0, Color.RED) # far plane
	_box(Vector3(0, 0, 20), 1.0, Color.ORANGE) # behind the camera: outside the view
	var ranged := _box(Vector3(-8, 0, -12), 1.0, Color.YELLOW) # visibility range
	ranged.visibility_range_end = 5.0
	_box(Vector3(10, 0, -50), 0.01, Color.CYAN) # too small
	var layered := _box(Vector3(-4, 3, -10), 1.0, Color.GRAY) # not in the cull mask of the camera
	layered.layers = 1 << 4
	hidden_room = _box(Vector3(4, 3, -10), 1.0, Color.MAGENTA) # hidden like room culling does it
	# Something behind a wall. The occluder is its own node; the wall that we see is not counted as hidden.
	_box(Vector3(0, 0, -20), 1.0, Color.BLUE) # occluded
	var occluder := OccluderInstance3D.new()
	var box_occluder := BoxOccluder3D.new()
	box_occluder.size = Vector3(4, 4, 0.5)
	occluder.occluder = box_occluder
	occluder.position = Vector3(0, 0, -6)
	add_child(occluder)
	var wall := _box(Vector3(0, 0, -6), 1.0, Color.DARK_GRAY)
	wall.scale = Vector3(4, 4, 0.5)


func _process(_delta: float) -> void:
	frames += 1
	if frames == 3:
		RenderingServer.instance_set_cull_hidden(hidden_room.get_instance(), true, true)
		CullingView.set_enabled(true)
		CullingView.set_box_reasons((1 << CullingView.REASON_MAX) - 1)
		CullingView.set_depth_mip(0)
		_check(CullingView.is_enabled(), "is_enabled() is false after set_enabled(true)")
	elif frames == 30:
		_stage_counts()
	elif frames == 34:
		_stage_frozen_on()
	elif frames == 40:
		_stage_frozen_check()
	elif frames == 46:
		_stage_unfrozen_check()
	elif frames == 50:
		_stage_off()


func _hidden(stats: Dictionary, reason: int) -> int:
	return stats["hidden"][reason]


func _stage_counts() -> void:
	var stats := CullingView.get_stats()
	print("counts: ", stats)
	_check(int(stats["geometry"]) == mesh_count, "geometry is %d, expected %d (the boxes of the view itself must not be counted)" % [stats["geometry"], mesh_count])
	_check(int(stats["drawn"]) >= 2, "expected the green box and the wall to be drawn, drawn is %d" % stats["drawn"])
	for reason in [CullingView.REASON_LAYER, CullingView.REASON_ROOM, CullingView.REASON_FRUSTUM, CullingView.REASON_FAR_PLANE, CullingView.REASON_VISIBILITY_RANGE, CullingView.REASON_SMALL, CullingView.REASON_OCCLUSION]:
		_check(_hidden(stats, reason) == 1, "reason %d: %d objects, expected 1" % [reason, _hidden(stats, reason)])
	var total_hidden := 0
	for n in stats["hidden"]:
		total_hidden += n
	_check(int(stats["drawn"]) + total_hidden == int(stats["geometry"]), "drawn + hidden does not add up to geometry")
	_check(int(stats["boxes_shown"]) == total_hidden, "boxes_shown %d, expected %d" % [stats["boxes_shown"], total_hidden])
	var image := CullingView.get_depth_image()
	_check(image != null and image.get_width() > 0, "no picture of the occlusion buffer")
	if image != null and out_prefix != "":
		image.save_png(out_prefix + "_depth.png")
	if out_prefix != "":
		get_viewport().get_texture().get_image().save_png(out_prefix + "_boxes.png")
	before_freeze = stats


func _stage_frozen_on() -> void:
	CullingView.set_frozen(true)
	_check(CullingView.is_frozen(), "is_frozen() is false after set_frozen(true)")


func _stage_frozen_check() -> void:
	# Fly away and look at the scene from the side. Culling keeps the frozen camera, so the numbers must stay the same
	# and the frozen frustum is drawn in white.
	cam.position = Vector3(45, 30, 10)
	cam.look_at(Vector3(0, 0, -40))


func _stage_unfrozen_check() -> void:
	var frozen := CullingView.get_stats()
	print("frozen: ", frozen)
	_check(bool(frozen["frozen"]), "stats do not say frozen")
	for i in before_freeze["hidden"].size():
		_check(int(frozen["hidden"][i]) == int(before_freeze["hidden"][i]), "frozen: reason %d changed from %d to %d" % [i, before_freeze["hidden"][i], frozen["hidden"][i]])
	_check(int(frozen["drawn"]) == int(before_freeze["drawn"]), "frozen: drawn changed from %d to %d" % [before_freeze["drawn"], frozen["drawn"]])
	if out_prefix != "":
		get_viewport().get_texture().get_image().save_png(out_prefix + "_frozen.png")
	CullingView.set_frozen(false)


func _stage_off() -> void:
	var live := CullingView.get_stats()
	print("live again: ", live)
	_check(not bool(live["frozen"]), "still frozen after set_frozen(false)")
	_check(int(live["drawn"]) != int(before_freeze["drawn"]) or _hidden(live, CullingView.REASON_FRUSTUM) != 1, "turning the camera changed nothing after unfreezing")
	CullingView.set_enabled(false)
	var off := CullingView.get_stats()
	_check(int(off["geometry"]) == 0, "numbers are not cleared when the view is off")
	_finish()


func _finish() -> void:
	if failures.is_empty():
		print("RESULT: PASS")
		get_tree().quit(0)
	else:
		for f in failures:
			printerr("FAIL: ", f)
		print("RESULT: FAIL ", "; ".join(failures))
		get_tree().quit(1)
