extends Node3D

# Records one frame with FrameDebugger and checks the result. Prints "RESULT: PASS" or "RESULT: FAIL <reason>"
# and exits with code 0 or 1. Run with Forward+ or Mobile (--rendering-method), never headless.
# User arguments (after "--"):
#   --dump        print every pass and draw call
#   --out=<name>  save the pictures of the steps as <name>_<n>.png

var frames := 0
var requested := false
var dump := false
var failures: PackedStringArray = []
var out_prefix := ""
var opaque_step := -1
var opaque_draws := 0
var images: Array = []
var image_requests: Array = []


func _check(cond: bool, message: String) -> void:
	if not cond:
		failures.append(message)


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a == "--dump":
			dump = true
		elif a.begins_with("--out="):
			out_prefix = a.substr(6)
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
	FrameDebugger.step_image_ready.connect(_on_image)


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
		if opaque_step < 0 and n > 0 and strings[s["label"]].contains("Opaque"):
			opaque_step = i
			opaque_draws = n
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
	_check(opaque_step >= 0, "no opaque pass found")
	if not failures.is_empty() or opaque_step < 0:
		_finish("")
		return
	# Pictures: after the first draw call, after the whole opaque pass, and after the last pass (the screen copy is not readable).
	image_requests = [[opaque_step, 1], [opaque_step, -1], [steps.size() - 2, -1], [steps.size() - 1, -1]]
	_next_image()


func _next_image() -> void:
	if images.size() == image_requests.size():
		_verify_images()
		return
	var r: Array = image_requests[images.size()]
	FrameDebugger.request_step_image(r[0], r[1])


func _on_image(step: int, limit: int, image: Image, note: String) -> void:
	var r: Array = image_requests[images.size()]
	_check(step == r[0] and limit == r[1], "picture answers another request")
	images.append([image, note])
	if dump:
		print("picture step=%d limit=%d: %s, note=%s" % [step, limit, str(image.get_size()) if image else "none", note])
	if image and out_prefix != "":
		image.save_png("%s_%d.png" % [out_prefix, images.size() - 1])
	_next_image()


func _verify_images() -> void:
	var first: Image = images[0][0]
	var whole: Image = images[1][0]
	var tonemap: Image = images[2][0]
	_check(first != null and whole != null, "no picture after the opaque pass")
	if first and whole:
		_check(first.get_size() == whole.get_size() and first.get_width() > 0, "pictures have different sizes")
		_check(first.get_data() != whole.get_data(), "picture after 1 draw call equals the picture after the whole pass")
		var lit := 0
		var d := whole.get_data()
		for i in range(0, d.size(), 4):
			if d[i] != 0 or d[i + 1] != 0 or d[i + 2] != 0:
				lit += 1
		_check(lit > 100, "picture after the opaque pass is black")
	_check(tonemap != null, "no picture after the tonemap pass")
	_check(images[3][0] == null and str(images[3][1]) != "", "the pass that draws to the window should give a note and no picture")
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
