extends SceneTree
## Checks the PhysicsDebugger (debug builds only): it is started from the project settings, counts the
## physics objects by state and warns about a fast body without continuous collision detection.
## Run: godot --headless --fixed-fps 60 --path tools/godot-noa/tests/physics_debugger -s check.gd
## With "-- shot" it saves a screenshot of the debug view to /tmp/physics_debugger.png (needs a window and a GPU or
## lavapipe, not --headless).
## Prints "RESULT: PASS" or "RESULT: FAIL" and exits with 0 or 1.

var _failures := 0
var _checks := 0


func check(ok: bool, what: String) -> void:
	_checks += 1
	if not ok:
		_failures += 1
		print("FAIL: ", what)


func body3(kind: String, pos: Vector3, size := Vector3(1, 1, 1)) -> CollisionObject3D:
	var body: CollisionObject3D
	match kind:
		"static": body = StaticBody3D.new()
		"animatable": body = AnimatableBody3D.new()
		"rigid": body = RigidBody3D.new()
		"area": body = Area3D.new()
		"character": body = CharacterBody3D.new()
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = size
	shape.shape = box
	body.add_child(shape)
	body.position = pos # Before it enters the tree: a kinematic body that is teleported would shove its neighbours.
	root.add_child(body)
	return body


func body2(kind: String, pos: Vector2, size := Vector2(20, 20)) -> CollisionObject2D:
	var body: CollisionObject2D
	match kind:
		"static": body = StaticBody2D.new()
		"rigid": body = RigidBody2D.new()
		"area": body = Area2D.new()
		"character": body = CharacterBody2D.new()
	var shape := CollisionShape2D.new()
	var rect := RectangleShape2D.new()
	rect.size = size
	shape.shape = rect
	body.add_child(shape)
	body.position = pos
	root.add_child(body)
	return body


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	await process_frame
	var debugger := root.get_node_or_null("PhysicsDebugger") as PhysicsDebugger
	check(debugger != null, "the project settings start a PhysicsDebugger")
	if debugger == null:
		_finish()
		return
	check(debugger.is_enabled(), "it starts enabled")
	check(debugger.toggle_key == KEY_F4, "toggle key comes from the settings")

	# 3D: static, animatable (kinematic), sleeping rigid body, awake rigid body, trigger, character,
	# and a fast thin box without continuous collision detection.
	body3("static", Vector3(0, -10, 0), Vector3(50, 1, 50))
	body3("animatable", Vector3(5, 0, 0))
	var sleeper := body3("rigid", Vector3(-5, 0, 0)) as RigidBody3D
	sleeper.gravity_scale = 0.0
	var awake := body3("rigid", Vector3(0, 5, 0)) as RigidBody3D
	awake.gravity_scale = 0.0
	awake.linear_velocity = Vector3(1, 0, 0)
	body3("area", Vector3(0, 0, 5))
	body3("character", Vector3(0, 0, -5))
	var fast := body3("rigid", Vector3(0, 20, 0), Vector3(0.1, 0.1, 0.1)) as RigidBody3D
	fast.name = "FastBox"
	fast.gravity_scale = 0.0
	fast.linear_velocity = Vector3(100, 0, 0)

	# 2D: static, awake, trigger, character.
	body2("static", Vector2(0, 600), Vector2(1000, 20))
	var ball := body2("rigid", Vector2(0, 0)) as RigidBody2D
	ball.gravity_scale = 0.0
	ball.linear_velocity = Vector2(10, 0)
	body2("area", Vector2(200, 0))
	body2("character", Vector2(-200, 0))

	await physics_frame
	await physics_frame
	# A body can only be put to sleep once the physics server knows it.
	sleeper.sleeping = true
	await physics_frame
	await process_frame

	var s3 := debugger.get_statistics_3d()
	check(s3.get("bodies", -1) == 7, "3D bodies %s" % s3)
	check(s3.get("static", -1) == 1, "3D static %s" % s3)
	check(s3.get("kinematic", -1) == 1, "3D kinematic (animatable) %s" % s3)
	check(s3.get("sleeping", -1) == 1, "3D sleeping %s" % s3)
	check(s3.get("awake", -1) == 2, "3D awake %s" % s3)
	check(s3.get("trigger", -1) == 1, "3D trigger %s" % s3)
	check(s3.get("character", -1) == 1, "3D character %s" % s3)
	var s2 := debugger.get_statistics_2d()
	check(s2.get("bodies", -1) == 4, "2D bodies %s" % s2)
	check(s2.get("static", -1) == 1 and s2.get("awake", -1) == 1 and s2.get("trigger", -1) == 1 and s2.get("character", -1) == 1, "2D categories %s" % s2)

	# A body that is moved by a script shows up from the tree watcher without a restart.
	var late := body3("static", Vector3(0, -20, 0)) as StaticBody3D
	await process_frame
	check(debugger.get_statistics_3d().get("static", -1) == 2, "a body added later is counted")
	late.queue_free()
	await process_frame
	await process_frame
	check(debugger.get_statistics_3d().get("static", -1) == 1, "a body removed later is not counted")

	# Warnings are computed twice a second.
	await create_timer(0.8).timeout
	var warnings := debugger.get_warnings()
	var found_fast := false
	for w in warnings:
		if "FastBox" in w and "tunnel" in w:
			found_fast = true
		check(found_fast, "warns about the fast body: %s" % [warnings])
	check(not (warnings.size() > 1), "no other warnings: %s" % [warnings])

	if "shot" in OS.get_cmdline_user_args():
		await _shot()

	# Switching off removes everything; switching on again starts over.
	debugger.enabled = false
	check(debugger.get_statistics_3d().is_empty(), "disabled debugger has no statistics")
	check(debugger.get_warnings().is_empty(), "disabled debugger has no warnings")
	await process_frame
	debugger.enabled = true
	await process_frame
	check(debugger.get_statistics_3d().get("bodies", -1) == 7, "enabling again counts the bodies")

	_finish()


func _shot() -> void:
	var camera := Camera3D.new()
	root.add_child(camera)
	camera.global_position = Vector3(0, 8, 24)
	camera.look_at(Vector3(0, 0, 0))
	camera.current = true
	await process_frame
	await process_frame
	await process_frame
	root.get_viewport().get_texture().get_image().save_png("/tmp/physics_debugger.png")


func _finish() -> void:
	print("checks: %d, failures: %d" % [_checks, _failures])
	print("RESULT: ", "PASS" if _failures == 0 else "FAIL")
	quit(0 if _failures == 0 else 1)
