extends Node
# Thread scaling scenarios. Run through run.py (see README.md), which sets the pool size per run.
#   godot --headless --fixed-fps 60 -- scenario=<name> n=<size> frames=<frames> [work=<k>]

var scenario := "pool_group"
var n := 1000
var frames := 100
var work := 20
var frame_i := 0
var t_start := 0
var t_total := 0
var warmup := 5
var extra := {}

func _args() -> void:
	for a in OS.get_cmdline_user_args():
		var kv := a.split("=")
		if kv.size() != 2:
			continue
		match kv[0]:
			"scenario": scenario = kv[1]
			"n": n = int(kv[1])
			"frames": frames = int(kv[1])
			"work": work = int(kv[1])

func _ready() -> void:
	_args()
	extra["pool_threads"] = int(ProjectSettings.get_setting("threading/worker_pool/max_threads", -1))
	call("_setup_" + scenario)
	set_process(true)

func _finish(per_frame_us: float, units := 0) -> void:
	var r := {"scenario": scenario, "n": n, "frames": frames, "us_per_frame": per_frame_us, "work": work,
		"cores": OS.get_processor_count(), "pool": extra.get("pool_threads", -1)}
	print("RESULT ", scenario, " ", JSON.stringify(r))
	get_tree().quit()

# --- pure pool scenarios: measured inside one call, no frames needed ---------------------------

var sink := PackedFloat32Array()

func _elem(i: int) -> void:
	var a := 0.0
	for k in work:
		a += float(k + i) * 0.5
	if a < -1.0:  # never true; keeps the loop from being treated as dead code without a shared write
		print(a)

func _setup_pool_group() -> void:
	# one big group of n elements, `work` loop steps each, repeated `frames` times
	sink.resize(4096)
	var t := Time.get_ticks_usec()
	for f in frames:
		var id := WorkerThreadPool.add_group_task(_elem, n, -1, true)
		WorkerThreadPool.wait_for_group_task_completion(id)
	_finish(float(Time.get_ticks_usec() - t) / frames)

func _setup_pool_group_small() -> void:
	# many small groups (like physics constraint setup with few islands): n elements, repeated `frames` times
	sink.resize(4096)
	var t := Time.get_ticks_usec()
	for f in frames:
		var id := WorkerThreadPool.add_group_task(_elem, n, -1, true)
		WorkerThreadPool.wait_for_group_task_completion(id)
	_finish(float(Time.get_ticks_usec() - t) / frames)

func _setup_pool_tasks() -> void:
	# n separate tasks per round (submit cost, lock contention), repeated `frames` times
	sink.resize(4096)
	var t := Time.get_ticks_usec()
	for f in frames:
		var ids := PackedInt64Array()
		ids.resize(n)
		for i in n:
			ids[i] = WorkerThreadPool.add_task(_elem.bind(i), true)
		for i in n:
			WorkerThreadPool.wait_for_task_completion(ids[i])
	_finish(float(Time.get_ticks_usec() - t) / frames)

# --- scene scenarios: measured over frames ---------------------------------------------------

func _make_anim_character(parent: Node, tracks: int, threaded: bool) -> void:
	# one root with `tracks` child Node3D and an AnimationPlayer animating position + rotation of each
	var root := Node3D.new()
	if threaded:
		root.process_thread_group = Node.PROCESS_THREAD_GROUP_SUB_THREAD
	parent.add_child(root)
	var anim := Animation.new()
	anim.length = 1.0
	anim.loop_mode = Animation.LOOP_LINEAR
	for k in tracks:
		var child := Node3D.new()
		child.name = "N%d" % k
		root.add_child(child)
		var t := anim.add_track(Animation.TYPE_POSITION_3D)
		anim.track_set_path(t, NodePath("N%d" % k))
		anim.position_track_insert_key(t, 0.0, Vector3(0, 0, 0))
		anim.position_track_insert_key(t, 0.5, Vector3(1, k, 0))
		anim.position_track_insert_key(t, 1.0, Vector3(0, 0, 0))
		var r := anim.add_track(Animation.TYPE_ROTATION_3D)
		anim.track_set_path(r, NodePath("N%d" % k))
		anim.rotation_track_insert_key(r, 0.0, Quaternion())
		anim.rotation_track_insert_key(r, 0.5, Quaternion(Vector3.UP, 1.0))
		anim.rotation_track_insert_key(r, 1.0, Quaternion())
	var lib := AnimationLibrary.new()
	lib.add_animation("loop", anim)
	var ap := AnimationPlayer.new()
	ap.add_animation_library("", lib)
	root.add_child(ap)
	ap.root_node = NodePath("..")
	ap.play("loop")

func _setup_anim_main() -> void:
	for i in n:
		_make_anim_character(self, work, false)

func _setup_anim_threaded() -> void:
	for i in n:
		_make_anim_character(self, work, true)

func _setup_thread_groups() -> void:
	# n groups owned by SUB_THREAD nodes, each with 50 children running a script _process
	for g in n:
		var owner_node := Node.new()
		owner_node.process_thread_group = Node.PROCESS_THREAD_GROUP_SUB_THREAD
		add_child(owner_node)
		for c in 50:
			var w := Node.new()
			w.set_script(load("res://worker.gd"))
			w.work = work
			owner_node.add_child(w)

func _setup_main_group() -> void:
	# same amount of work as thread_groups but all on the main thread (baseline)
	for g in n:
		var owner_node := Node.new()
		add_child(owner_node)
		for c in 50:
			var w := Node.new()
			w.set_script(load("res://worker.gd"))
			w.work = work
			owner_node.add_child(w)

func _setup_physics_3d_islands() -> void:
	# n spheres, each over its own small box = n independent islands
	var shape := SphereShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(1.5, 0.2, 1.5)
	var side := int(ceil(sqrt(float(n))))
	for i in n:
		var pos := Vector3((i % side) * 3.0, 0, (i / side) * 3.0)
		var sb := StaticBody3D.new()
		var cs := CollisionShape3D.new()
		cs.shape = box
		sb.add_child(cs)
		sb.position = pos
		add_child(sb)
		var rb := RigidBody3D.new()
		var cs2 := CollisionShape3D.new()
		cs2.shape = shape
		rb.add_child(cs2)
		rb.position = pos + Vector3(0.1, 1.5, 0.0)
		add_child(rb)

func _setup_physics_3d_stacks() -> void:
	# n boxes in stacks of 4 on a floor, bodies never sleep: many separate islands that stay active
	var box := BoxShape3D.new()
	var floor_body := StaticBody3D.new()
	var fs := CollisionShape3D.new()
	var fb := BoxShape3D.new()
	fb.size = Vector3(1000, 1, 1000)
	fs.shape = fb
	floor_body.add_child(fs)
	floor_body.position.y = -0.5
	add_child(floor_body)
	var side := int(ceil(sqrt(float(n) / 4.0)))
	for i in n:
		var stack := i / 4
		var rb := RigidBody3D.new()
		rb.can_sleep = false
		var cs := CollisionShape3D.new()
		cs.shape = box
		rb.add_child(cs)
		rb.position = Vector3((stack % side) * 3.0, 0.5 + (i % 4) * 1.02, (stack / side) * 3.0)
		add_child(rb)

func _setup_physics_3d_pile() -> void:
	# n boxes dropped into one pile = one big island (Amdahl case)
	var box := BoxShape3D.new()
	var floor_body := StaticBody3D.new()
	var fs := CollisionShape3D.new()
	var fb := BoxShape3D.new()
	fb.size = Vector3(40, 1, 40)
	fs.shape = fb
	floor_body.add_child(fs)
	floor_body.position.y = -0.5
	add_child(floor_body)
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for i in n:
		var rb := RigidBody3D.new()
		var cs := CollisionShape3D.new()
		cs.shape = box
		rb.add_child(cs)
		rb.position = Vector3(rng.randf_range(-3, 3), 1.0 + i * 0.25, rng.randf_range(-3, 3))
		add_child(rb)

func _setup_physics_2d_islands() -> void:
	var circle := CircleShape2D.new()
	circle.radius = 8
	var rect := RectangleShape2D.new()
	rect.size = Vector2(40, 6)
	var side := int(ceil(sqrt(float(n))))
	for i in n:
		var pos := Vector2((i % side) * 80.0, (i / side) * 80.0)
		var sb := StaticBody2D.new()
		var cs := CollisionShape2D.new()
		cs.shape = rect
		sb.add_child(cs)
		sb.position = pos + Vector2(0, 40)
		add_child(sb)
		var rb := RigidBody2D.new()
		var cs2 := CollisionShape2D.new()
		cs2.shape = circle
		rb.add_child(cs2)
		rb.position = pos + Vector2(3, 0)
		add_child(rb)

func _process(_d: float) -> void:
	if scenario.begins_with("pool_"):
		return
	frame_i += 1
	if frame_i == warmup:
		t_start = Time.get_ticks_usec()
	elif frame_i == warmup + frames:
		_finish(float(Time.get_ticks_usec() - t_start) / frames)
