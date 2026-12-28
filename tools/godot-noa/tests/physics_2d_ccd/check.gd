extends SceneTree

var _failures := 0


func _init() -> void:
	_run.call_deferred()


func _check(ok: bool, what: String) -> void:
	if not ok:
		_failures += 1
		print("FAIL: ", what)


func _wall(size: Vector2, one_way := false, bounce := 0.0) -> StaticBody2D:
	var wall := StaticBody2D.new()
	var cs := CollisionShape2D.new()
	var s := RectangleShape2D.new()
	s.size = size
	cs.shape = s
	cs.one_way_collision = one_way
	wall.add_child(cs)
	var m := PhysicsMaterial.new()
	m.bounce = bounce
	wall.physics_material_override = m
	root.add_child(wall)
	return wall


func _ball(mode: int, pos: Vector2, vel: Vector2, bounce := 0.0, square := false) -> RigidBody2D:
	var b := RigidBody2D.new()
	var c := CollisionShape2D.new()
	if square:
		var r := RectangleShape2D.new()
		r.size = Vector2(20, 20)
		c.shape = r
	else:
		var sh := CircleShape2D.new()
		sh.radius = 10
		c.shape = sh
	b.add_child(c)
	b.gravity_scale = 0
	b.continuous_cd = mode
	b.linear_damp_mode = RigidBody2D.DAMP_MODE_REPLACE
	b.linear_damp = 0
	var m := PhysicsMaterial.new()
	m.bounce = bounce
	b.physics_material_override = m
	b.position = pos
	b.linear_velocity = vel
	root.add_child(b)
	return b


func _ticks(n: int) -> void:
	for i in n:
		await physics_frame


func _run() -> void:
	var wall := _wall(Vector2(5, 2000))
	for mode in [RigidBody2D.CCD_MODE_CAST_RAY, RigidBody2D.CCD_MODE_CAST_SHAPE]:
		for square in [false, true]:
			for speed in [600, 1500, 3000, 6000]:
				var passed := 0
				for k in 10:
					var b := _ball(mode, Vector2(-300 - k * 17.3, k * 20 - 100), Vector2(speed, 0), 0.0, square)
					await _ticks(60)
					if b.position.x > 0.0:
						passed += 1
					b.queue_free()
				_check(passed == 0, "mode %d %s ball at %d px/s passed the wall %d/10 times" % [mode, "square" if square else "round", speed, passed])
	wall.queue_free()

	# A bounce still comes back (both modes), and with similar speed.
	var bouncy := _wall(Vector2(5, 2000), false, 1.0)
	for mode in [RigidBody2D.CCD_MODE_CAST_RAY, RigidBody2D.CCD_MODE_CAST_SHAPE]:
		var b := _ball(mode, Vector2(-300, 0), Vector2(3000, 0), 1.0)
		await _ticks(60)
		_check(b.linear_velocity.x < -1000.0 and b.position.x < 0.0, "mode %d bounce: x=%d vx=%d" % [mode, b.position.x, b.linear_velocity.x])
		b.queue_free()
	bouncy.queue_free()

	# One-way platform: stops from above, lets the ball through from below.
	var plat := _wall(Vector2(2000, 5), true)
	for mode in [RigidBody2D.CCD_MODE_CAST_RAY, RigidBody2D.CCD_MODE_CAST_SHAPE]:
		var down := _ball(mode, Vector2(0, -300), Vector2(0, 3000))
		var up := _ball(mode, Vector2(30, 300), Vector2(0, -3000))
		await _ticks(60)
		_check(down.position.y < 50.0, "mode %d one-way: ball from above went through (y=%d)" % [mode, down.position.y])
		_check(up.position.y < -50.0, "mode %d one-way: ball from below was blocked (y=%d)" % [mode, up.position.y])
		down.queue_free()
		up.queue_free()
	plat.queue_free()

	# A thin dynamic body is hit and pushed away, not skipped.
	for mode in [RigidBody2D.CCD_MODE_CAST_RAY, RigidBody2D.CCD_MODE_CAST_SHAPE]:
		var thin := RigidBody2D.new()
		var tc := CollisionShape2D.new()
		var ts := RectangleShape2D.new()
		ts.size = Vector2(4, 300)
		tc.shape = ts
		thin.add_child(tc)
		thin.gravity_scale = 0
		thin.position = Vector2(500, 0)
		thin.mass = 5
		root.add_child(thin)
		var b := _ball(mode, Vector2(0, 0), Vector2(4000, 0))
		await _ticks(30)
		_check(thin.linear_velocity.x > 50.0 and b.position.x < 1000.0, "mode %d thin body: ball x=%d, body vx=%d" % [mode, b.position.x, thin.linear_velocity.x])
		b.queue_free()
		thin.queue_free()

	print("RESULT: ", "PASS" if _failures == 0 else "FAIL (%d)" % _failures)
	quit(0 if _failures == 0 else 1)
