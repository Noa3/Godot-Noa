extends Node
## Measures one configuration of physics interpolation, physics threads and rendering thread.
## Prints one line "BENCH_RESULT {json}" and quits. Arguments after "--": --seconds=N --bodies=N --warmup=N

const FIXED_FRAMES := 180 # State hashes are taken after this many physics frames.

var seconds := 10.0
var warmup := 2.0
var body_count := 300

var bodies_3d: Array[RigidBody3D] = []
var bodies_2d: Array[RigidBody2D] = []
var probe: Node3D
var probe_2d: Node2D
var net_target: Node3D
var net_interp: Node
var tracer: Object
var camera: Camera3D

var elapsed := 0.0
var drawn_at_start := -1
var frame_ms: PackedFloat64Array = []
var steps: PackedFloat64Array = []
var physics_ms_sum := 0.0
var process_ms_sum := 0.0
var monitor_samples := 0
var last_probe_x := NAN
var wrapped := true
var ray_ok := 0
var ray_fail := 0
var ray2d_ok := 0
var ray2d_fail := 0
var tracer_hits := 0
var tracer_calls := 0
var physics_frames_measured := 0
var hash_3d := ""
var hash_2d := ""
var net_mode := -1
var main_thread_id := OS.get_thread_caller_id()
var script_errors_in_physics := 0


func _ready() -> void:
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--seconds="):
			seconds = float(arg.get_slice("=", 1))
		elif arg.begins_with("--warmup="):
			warmup = float(arg.get_slice("=", 1))
		elif arg.begins_with("--bodies="):
			body_count = int(arg.get_slice("=", 1))
	if DisplayServer.get_name() != "headless":
		# A hidden or covered window can get no frame callbacks from the compositor and is then throttled or not drawn.
		DisplayServer.window_set_flag(DisplayServer.WINDOW_FLAG_ALWAYS_ON_TOP, true)
		DisplayServer.window_move_to_foreground()
	_build_3d()
	_build_2d()
	_build_modules()


func _build_3d() -> void:
	camera = Camera3D.new()
	camera.physics_interpolation_mode = Node.PHYSICS_INTERPOLATION_MODE_OFF
	camera.position = Vector3(0, 9, 22)
	camera.look_at_from_position(camera.position, Vector3(0, 3, 0))
	add_child(camera)
	var light := DirectionalLight3D.new()
	light.rotation_degrees = Vector3(-50, 30, 0)
	light.shadow_enabled = true
	add_child(light)

	var floor_body := StaticBody3D.new()
	var floor_shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(60, 1, 60)
	floor_shape.shape = box
	floor_body.add_child(floor_shape)
	floor_body.position = Vector3(0, -0.5, 0)
	var floor_mesh := MeshInstance3D.new()
	var plane := BoxMesh.new()
	plane.size = box.size
	floor_mesh.mesh = plane
	floor_body.add_child(floor_mesh)
	add_child(floor_body)

	var cube_mesh := BoxMesh.new()
	var cube_shape := BoxShape3D.new()
	var rng := RandomNumberGenerator.new()
	rng.seed = 1234
	for i in body_count:
		var body := RigidBody3D.new()
		var shape := CollisionShape3D.new()
		shape.shape = cube_shape
		body.add_child(shape)
		var mesh := MeshInstance3D.new()
		mesh.mesh = cube_mesh
		body.add_child(mesh)
		body.position = Vector3(rng.randf_range(-4, 4), 1.0 + (i % 40) * 1.2, rng.randf_range(-4, 4))
		add_child(body)
		bodies_3d.append(body)

	# A mover that runs in the physics frame, drawn between two ticks. This shows how smooth the interpolation is.
	probe = MeshInstance3D.new()
	(probe as MeshInstance3D).mesh = SphereMesh.new()
	probe.position = Vector3(-20, 2, 8)
	add_child(probe)


func _build_2d() -> void:
	var floor_body := StaticBody2D.new()
	var floor_shape := CollisionShape2D.new()
	var rect := RectangleShape2D.new()
	rect.size = Vector2(1200, 20)
	floor_shape.shape = rect
	floor_body.add_child(floor_shape)
	floor_body.position = Vector2(300, 700)
	add_child(floor_body)
	var circle := CircleShape2D.new()
	circle.radius = 8
	var rng := RandomNumberGenerator.new()
	rng.seed = 4321
	for i in body_count:
		var body := RigidBody2D.new()
		var shape := CollisionShape2D.new()
		shape.shape = circle
		body.add_child(shape)
		body.position = Vector2(rng.randf_range(100, 500), 100 + (i % 30) * 18)
		add_child(body)
		bodies_2d.append(body)
	probe_2d = Node2D.new()
	probe_2d.position = Vector2(0, 50)
	add_child(probe_2d)


func _build_modules() -> void:
	# Modules of the fork that touch physics or rendering. They are optional, a missing class is skipped.
	if ClassDB.class_exists("ProjectileTracer3D"):
		tracer = ClassDB.instantiate("ProjectileTracer3D")
	if ClassDB.class_exists("NetInterpolator"):
		net_target = Node3D.new()
		net_target.name = "NetTarget"
		net_target.set_multiplayer_authority(2) # Not ours, so the interpolator drives it.
		add_child(net_target)
		net_interp = ClassDB.instantiate("NetInterpolator")
		net_interp.set("properties", PackedStringArray(["position"]))
		add_child(net_interp)
		net_interp.set("target_path", net_interp.get_path_to(net_target))


func _physics_process(delta: float) -> void:
	if elapsed < warmup and physics_frames_measured == 0:
		pass
	# The mover advances in the physics frame.
	probe.position.x += 6.0 * delta
	probe_2d.position.x += 240.0 * delta
	if probe.position.x > 20.0:
		probe.position.x = -20.0
		probe.reset_physics_interpolation()
		wrapped = true
	if probe_2d.position.x > 600.0:
		probe_2d.position.x = 0.0
		probe_2d.reset_physics_interpolation()
		wrapped = true

	# Space queries are only allowed in the physics frame; with a physics thread this is where it can fail.
	var space := get_viewport().world_3d.direct_space_state
	if space == null:
		ray_fail += 1
	else:
		var query := PhysicsRayQueryParameters3D.create(Vector3(15, 5, 15), Vector3(15, -5, 15))
		if space.intersect_ray(query).is_empty():
			ray_fail += 1
		else:
			ray_ok += 1
		if tracer != null:
			tracer_calls += 1
			var result = tracer.call("trace", space, Vector3(12, 5, 12), Vector3(0, -40, 0))
			if result is Dictionary and result.get("hit", false):
				tracer_hits += 1
	var space2d := get_viewport().world_2d.direct_space_state
	if space2d == null:
		ray2d_fail += 1
	else:
		var q2 := PhysicsRayQueryParameters2D.create(Vector2(300, 0), Vector2(300, 800))
		if space2d.intersect_ray(q2).is_empty():
			ray2d_fail += 1
		else:
			ray2d_ok += 1

	if net_interp != null and net_target != null:
		var t := Time.get_ticks_usec() / 1000000.0
		net_interp.call("push_values", [Vector3(sin(t), 0, 0)])

	physics_frames_measured += 1
	if physics_frames_measured == FIXED_FRAMES:
		hash_3d = _hash_3d()
		hash_2d = _hash_2d()


func _process(delta: float) -> void:
	elapsed += delta
	if elapsed < warmup:
		return
	if drawn_at_start < 0:
		drawn_at_start = Engine.get_frames_drawn()
	frame_ms.append(delta * 1000.0)
	physics_ms_sum += Performance.get_monitor(Performance.TIME_PHYSICS_PROCESS) * 1000.0
	process_ms_sum += Performance.get_monitor(Performance.TIME_PROCESS) * 1000.0
	monitor_samples += 1

	var x := probe.get_global_transform_interpolated().origin.x
	if not is_nan(last_probe_x) and not wrapped:
		steps.append(x - last_probe_x)
	last_probe_x = x
	wrapped = false

	if net_target != null and net_mode < 0:
		net_mode = net_target.physics_interpolation_mode

	if elapsed >= warmup + seconds:
		_finish()


func _hash_3d() -> String:
	var acc := ""
	for body in bodies_3d:
		var p := body.global_position
		acc += "%.2f,%.2f,%.2f;" % [p.x, p.y, p.z]
	return str(acc.hash())


func _hash_2d() -> String:
	var acc := ""
	for body in bodies_2d:
		var p := body.global_position
		acc += "%.1f,%.1f;" % [p.x, p.y]
	return str(acc.hash())


func _mean(a: PackedFloat64Array) -> float:
	if a.is_empty():
		return 0.0
	var s := 0.0
	for v in a:
		s += v
	return s / a.size()


func _smooth(a: PackedFloat64Array) -> Dictionary:
	# Variation of the step per rendered frame (0 = perfectly even) and the part of frames that did not move.
	if a.size() < 10:
		return {"cv": -1.0, "frozen": -1.0}
	var m := _mean(a)
	var v := 0.0
	var frozen := 0
	for s in a:
		v += (s - m) * (s - m)
		if absf(s) < absf(m) * 0.1:
			frozen += 1
	return {"cv": snappedf(sqrt(v / a.size()) / maxf(absf(m), 1e-9), 0.001), "frozen": snappedf(float(frozen) / a.size(), 0.001)}


func _finish() -> void:
	var sorted := frame_ms.duplicate()
	sorted.sort()
	var s3 := _smooth(steps)
	# Frames that were really drawn; below 1.0 means the window was throttled or hidden and the timings are not valid.
	var headless := DisplayServer.get_name() == "headless"
	var drawn := Engine.get_frames_drawn() - drawn_at_start
	var result := {
		"display": DisplayServer.get_name(),
		"drawn_ratio": 1.0 if headless else snappedf(float(drawn) / maxf(frame_ms.size(), 1.0), 0.001),
		"frames": frame_ms.size(),
		"fps": snappedf(frame_ms.size() / (seconds), 0.1),
		"frame_ms_avg": snappedf(_mean(frame_ms), 0.001),
		"frame_ms_p99": snappedf(sorted[int(sorted.size() * 0.99)] if sorted.size() > 0 else 0.0, 0.001),
		"frame_ms_max": snappedf(sorted[sorted.size() - 1] if sorted.size() > 0 else 0.0, 0.001),
		"physics_ms_avg": snappedf(physics_ms_sum / maxi(monitor_samples, 1), 0.001),
		"process_ms_avg": snappedf(process_ms_sum / maxi(monitor_samples, 1), 0.001),
		"smooth_cv_3d": s3["cv"],
		"frozen_3d": s3["frozen"],
		"ray_ok": ray_ok,
		"ray_fail": ray_fail,
		"ray2d_ok": ray2d_ok,
		"ray2d_fail": ray2d_fail,
		"tracer_calls": tracer_calls,
		"tracer_hits": tracer_hits,
		"net_interp_target_mode": net_mode,
		"hash_3d": hash_3d,
		"hash_2d": hash_2d,
		"interpolation": get_tree().physics_interpolation,
		"physics_frames": Engine.get_physics_frames(),
	}
	print("BENCH_RESULT ", JSON.stringify(result))
	get_tree().quit()
