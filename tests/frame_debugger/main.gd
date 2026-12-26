extends Node3D

# Records one frame with FrameDebugger and checks the result. Prints "RESULT: PASS" or "RESULT: FAIL <reason>"
# and exits with code 0 or 1. Run with Forward+ or Mobile (--rendering-method), never headless.
# User arguments (after "--"):
#   --dump   print every pass and draw call

var frames := 0
var requested := false
var dump := false
var failures: PackedStringArray = []


func _check(cond: bool, message: String) -> void:
	if not cond:
		failures.append(message)


func _ready() -> void:
	dump = "--dump" in OS.get_cmdline_user_args()
	var cam := Camera3D.new()
	cam.position = Vector3(0, 3, 9)
	add_child(cam)
	cam.look_at(Vector3.ZERO)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	sun.shadow_enabled = true
	add_child(sun)

	# Five boxes that share mesh and material: Forward+ merges them into one instanced draw call.
	var shared_mesh := BoxMesh.new()
	var shared_mat := StandardMaterial3D.new()
	shared_mat.albedo_color = Color.RED
	for i in 5:
		var mi := MeshInstance3D.new()
		mi.mesh = shared_mesh
		mi.material_override = shared_mat
		mi.position = Vector3(i - 2, 0, 0)
		add_child(mi)
	# Four spheres with a material of their own: four draw calls that differ in uniform set 3 (material).
	var sphere := SphereMesh.new()
	for i in 4:
		var mi := MeshInstance3D.new()
		mi.mesh = sphere
		var m := StandardMaterial3D.new()
		m.albedo_color = Color.from_hsv(i / 4.0, 0.8, 0.9)
		mi.material_override = m
		mi.position = Vector3(i - 1.5, 1.5, 0)
		add_child(mi)

	_check(FrameDebugger.is_available(), "FrameDebugger is not available (needs Forward+ or Mobile)")
	FrameDebugger.frame_captured.connect(_on_captured)


func _process(_delta: float) -> void:
	frames += 1
	if frames == 10 and not requested:
		requested = true
		FrameDebugger.request_capture()
		_check(FrameDebugger.is_capture_pending(), "is_capture_pending() is false right after request_capture()")
	if frames > 300:
		_finish("no frame was captured within 300 frames")


func _on_captured(frame: Dictionary) -> void:
	var strings: PackedStringArray = frame["strings"]
	var steps: Array = frame["steps"]
	_check(steps.size() > 0, "capture has no steps")
	_check(str(frame["renderer"]) != "", "renderer name is empty")
	var total_draws := 0
	var saw_instanced := false
	var saw_same_state_run := false # Mobile does not merge yet: the five boxes are five draw calls that differ only in per-draw values.
	var saw_material_break := false
	for i in steps.size():
		var s: Dictionary = steps[i]
		_check(int(s["label"]) >= 0 and int(s["label"]) < strings.size(), "step %d has a bad label index" % i)
		var draws: PackedInt64Array = s["draws"]
		_check(draws.size() % 8 == 0, "step %d: draw array is not a multiple of 8" % i)
		var n := draws.size() / 8
		total_draws += n
		if dump:
			print("%2d %s | %s | draws=%d" % [i, strings[s["label"]], strings[s["target"]] if int(s["target"]) >= 0 else "-", n])
		for j in n:
			var o := j * 8
			var shader := int(draws[o])
			var vertices := int(draws[o + 1])
			var indices := int(draws[o + 2])
			var instances := int(draws[o + 3])
			var primitives := int(draws[o + 4])
			var flags := int(draws[o + 5])
			var sets := int(draws[o + 6])
			var indexed := int(draws[o + 7]) != 0
			_check(shader >= 0 and shader < strings.size(), "step %d draw %d: bad shader index" % [i, j])
			_check(instances >= 1, "step %d draw %d: instance count < 1" % [i, j])
			if indexed:
				_check(primitives == (indices / 3) * instances, "step %d draw %d: primitives do not match indices * instances" % [i, j])
			_check(((flags & 1) != 0) == (j == 0), "step %d draw %d: BREAK_FIRST_IN_PASS must be set on the first draw call only" % [i, j])
			if j == 0:
				_check(sets == 0, "step %d draw 0: first draw call must not report a uniform set difference" % i)
			if dump:
				print("     draw %d shader=%s v=%d i=%d inst=%d prim=%d flags=%d sets=%d" % [j, strings[shader], vertices, indices, instances, primitives, flags, sets])
			if instances == 5 and strings[s["label"]].contains("Opaque"):
				saw_instanced = true
			if j >= 4 and strings[s["label"]].contains("Opaque"):
				var same_state := true
				for k in range(j - 3, j + 1):
					same_state = same_state and int(draws[k * 8 + 5]) == 32 and int(draws[k * 8 + 6]) == 0
				saw_same_state_run = saw_same_state_run or same_state
			if j > 0 and (sets & 8) != 0 and (flags & 8) == 0 and strings[s["label"]].contains("Opaque"):
				saw_material_break = true # Same mesh, other material.
	_check(total_draws > 0, "capture has no draw calls")
	_check(saw_instanced or saw_same_state_run, "the five boxes with one mesh and material are neither one draw call with 5 instances nor draw calls that differ only in per-draw values")
	_check(saw_material_break, "no draw call in the opaque pass reports 'other material' (uniform set 3 differs)")
	_finish("")


func _finish(extra: String) -> void:
	if extra != "":
		failures.append(extra)
	if failures.is_empty():
		print("RESULT: PASS")
		get_tree().quit(0)
	else:
		for f in failures:
			print("RESULT: FAIL ", f)
		get_tree().quit(1)
