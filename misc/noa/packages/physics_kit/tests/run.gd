extends SceneTree
## Checks of the Physics Kit without a window:
##   godot --headless --fixed-fps 60 --path misc/noa/packages/physics_kit -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.

var failures := 0
var world: Node2D


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func ticks(n: int) -> void:
	for i in n:
		await physics_frame


func make_ball(pos: Vector2, gravity_scale := 0.0, mass := 1.0) -> RigidBody2D:
	var b := RigidBody2D.new()
	var cs := CollisionShape2D.new()
	var s := CircleShape2D.new()
	s.radius = 10.0
	cs.shape = s
	b.add_child(cs)
	b.mass = mass
	b.gravity_scale = gravity_scale
	b.linear_damp_mode = RigidBody2D.DAMP_MODE_REPLACE
	b.angular_damp_mode = RigidBody2D.DAMP_MODE_REPLACE
	b.linear_damp = 0.0
	b.angular_damp = 0.0
	b.position = pos
	world.add_child(b)
	return b


func make_box(pos: Vector2, size: Vector2, mass := 1.0) -> RigidBody2D:
	var b := RigidBody2D.new()
	var cs := CollisionShape2D.new()
	var s := RectangleShape2D.new()
	s.size = size
	cs.shape = s
	b.add_child(cs)
	b.mass = mass
	b.linear_damp_mode = RigidBody2D.DAMP_MODE_REPLACE
	b.angular_damp_mode = RigidBody2D.DAMP_MODE_REPLACE
	b.linear_damp = 0.0
	b.angular_damp = 0.0
	b.position = pos
	world.add_child(b)
	return b


func make_static(pos: Vector2) -> StaticBody2D:
	var b := StaticBody2D.new()
	var cs := CollisionShape2D.new()
	var s := RectangleShape2D.new()
	s.size = Vector2(20, 20)
	cs.shape = s
	b.add_child(cs)
	b.position = pos
	b.collision_layer = 0
	world.add_child(b)
	return b


func make_zone(effector: Effector2D, rect: Rect2) -> void:
	var cs := CollisionShape2D.new()
	var s := RectangleShape2D.new()
	s.size = rect.size
	cs.shape = s
	cs.position = rect.position + rect.size * 0.5
	effector.add_child(cs)
	world.add_child(effector)


func fresh_world() -> void:
	if world != null:
		world.queue_free()
		await process_frame
	world = Node2D.new()
	root.add_child(world)
	await process_frame


func _initialize() -> void:
	await process_frame
	await test_area()
	await test_point()
	await test_buoyancy()
	await test_surface_platform()
	await test_fixed()
	await test_distance()
	await test_target()
	await test_friction()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func test_area() -> void:
	await fresh_world()
	var ball := make_ball(Vector2(0, 0))
	var area := AreaEffector2D.new()
	area.force_magnitude = 10.0
	area.force_angle = 90.0
	make_zone(area, Rect2(-100, -100, 200, 4000))
	await ticks(60)
	# 10 N on 1 kg is 10 m/s^2 = 1000 px/s^2 for one second, straight down.
	check(ball.linear_velocity.y > 800.0 and ball.linear_velocity.y < 1100.0, "area effector: vy %s" % ball.linear_velocity.y)
	check(absf(ball.linear_velocity.x) < 1.0, "area effector: no sideways push")


func test_point() -> void:
	await fresh_world()
	var ball := make_ball(Vector2(80, 0))
	var point := PointEffector2D.new()
	point.force_magnitude = 5.0
	make_zone(point, Rect2(-100, -100, 200, 200))
	await ticks(30)
	check(ball.linear_velocity.x > 100.0, "point effector: positive pushes away: vx %s" % ball.linear_velocity.x)
	var other := make_ball(Vector2(-80, 0))
	point.force_magnitude = -5.0
	await ticks(30)
	check(other.linear_velocity.x > 50.0, "point effector: negative attracts: vx %s" % other.linear_velocity.x)


func test_buoyancy() -> void:
	await fresh_world()
	var water := BuoyancyEffector2D.new()
	water.density = 100.0
	make_zone(water, Rect2(-300, 0, 600, 400))
	var floater := make_box(Vector2(0, 100), Vector2(20, 20))
	await ticks(240)
	check(floater.position.y < 20.0 and floater.position.y > -30.0, "light body floats near the surface: y %s" % floater.position.y)
	var sinker_world := Node2D.new()
	var heavy := make_box(Vector2(200, 100), Vector2(20, 20), 50.0)
	await ticks(120)
	check(heavy.position.y > 150.0, "heavy body sinks: y %s" % heavy.position.y)
	sinker_world.free()


func test_surface_platform() -> void:
	await fresh_world()
	var belt := SurfaceEffector2D.new()
	belt.speed = 2.0
	world.add_child(belt)
	await ticks(2)
	check(belt.constant_linear_velocity.is_equal_approx(Vector2(200, 0)), "surface effector speed: %s" % belt.constant_linear_velocity)
	belt.rotation = PI / 2
	await ticks(2)
	check(belt.constant_linear_velocity.is_equal_approx(Vector2(0, 200)), "surface effector turns with the node: %s" % belt.constant_linear_velocity)
	var platform := PlatformEffector2D.new()
	var cs := CollisionShape2D.new()
	cs.shape = RectangleShape2D.new()
	platform.add_child(cs)
	world.add_child(platform)
	await ticks(2)
	check(cs.one_way_collision, "platform effector makes its shapes one-way")


func test_fixed() -> void:
	await fresh_world()
	var anchor := make_static(Vector2(-50, 0))
	var arm := make_box(Vector2(50, 0), Vector2(60, 20))
	arm.gravity_scale = 1.0
	var joint := FixedJoint2D.new()
	joint.position = Vector2(0, 0)
	joint.node_a = joint.get_path_to(anchor) if false else NodePath()
	world.add_child(joint)
	joint.node_a = joint.get_path_to(anchor)
	joint.node_b = joint.get_path_to(arm)
	await ticks(180)
	check(arm.position.distance_to(Vector2(50, 0)) < 6.0, "fixed joint holds the arm in place: %s" % arm.position)
	check(absf(arm.rotation) < 0.06, "fixed joint holds the rotation: %s" % arm.rotation)


func test_distance() -> void:
	await fresh_world()
	var anchor := make_static(Vector2(0, 0))
	var bob := make_ball(Vector2(100, 0), 1.0, 2.0)
	var joint := DistanceJoint2D.new()
	world.add_child(joint)
	joint.node_a = joint.get_path_to(anchor)
	joint.node_b = joint.get_path_to(bob)
	var worst := 0.0
	for i in 240:
		await physics_frame
		if i > 10:
			worst = maxf(worst, absf(bob.position.length() - 100.0))
	check(worst < 4.0, "distance joint keeps the length (worst error %.2f px)" % worst)
	check(bob.position.y > 20.0, "the bob swings down: %s" % bob.position)


func test_target() -> void:
	await fresh_world()
	var ball := make_ball(Vector2(0, 0))
	var joint := TargetJoint2D.new()
	world.add_child(joint)
	joint.body = joint.get_path_to(ball)
	joint.target = Vector2(200, 50)
	await ticks(240)
	check(ball.position.distance_to(Vector2(200, 50)) < 15.0, "target joint pulls to the target: %s" % ball.position)


func test_friction() -> void:
	await fresh_world()
	var ball := make_ball(Vector2(0, 0))
	ball.linear_velocity = Vector2(300, 0)
	var joint := FrictionJoint2D.new()
	joint.max_force = 1.0
	world.add_child(joint)
	joint.node_a = joint.get_path_to(ball)
	await ticks(60)
	# 1 N on 1 kg is 100 px/s^2: 300 - 100 after one second.
	check(ball.linear_velocity.x > 180.0 and ball.linear_velocity.x < 220.0, "friction joint slows the body: vx %s" % ball.linear_velocity.x)
