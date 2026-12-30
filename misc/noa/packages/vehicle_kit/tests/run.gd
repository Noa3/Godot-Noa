extends SceneTree
## Tests of the Vehicle Kit. Run: godot --headless --fixed-fps 60 --path misc/noa/packages/vehicle_kit -s tests/run.gd
## With "-- perf" it also measures the script cost per wheel for 1, 10 and 50 cars.
## Prints "RESULT: PASS" or "RESULT: FAIL" and exits with 0 or 1.

const MASS := 1200.0

var _failures := 0
var _checks := 0


func check(ok: bool, what: String) -> void:
	_checks += 1
	if not ok:
		_failures += 1
		print("FAIL: ", what)


func make_floor(tilt_degrees := 0.0) -> StaticBody3D:
	var floor_body := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(2000, 1, 2000)
	shape.shape = box
	shape.position = Vector3(0, -0.5, 0)
	floor_body.add_child(shape)
	floor_body.rotation.x = deg_to_rad(tilt_degrees)
	root.add_child(floor_body)
	return floor_body


## A car with 4 wheels. Wheel mounts are 0.2 m below the body origin; the body rests about 0.62 m above the ground.
func make_car(pos: Vector3, with_wheels := true) -> Dictionary:
	var body := RigidBody3D.new()
	body.mass = MASS
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(1.8, 0.5, 4.0)
	shape.shape = box
	body.add_child(shape)
	var wheels := []
	if with_wheels:
		for x in [-0.9, 0.9]:
			for z in [-1.4, 1.4]:
				var wheel := WheelCollider3D.new()
				wheel.radius = 0.35
				wheel.position = Vector3(x, -0.2, z)
				body.add_child(wheel)
				wheels.append(wheel)
	body.position = pos
	root.add_child(body)
	return {"body": body, "wheels": wheels}


func frames(count: int) -> void:
	for i in count:
		await physics_frame



func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	_test_curve()
	var floor_body := make_floor()
	await physics_frame

	# Settling on the suspension.
	var car := make_car(Vector3(0, 0.8, 0))
	var body: RigidBody3D = car.body
	var wheels: Array = car.wheels
	await frames(240)
	var all_grounded := true
	var load_sum := 0.0
	for w in wheels:
		all_grounded = all_grounded and w.is_grounded()
		load_sum += w.get_suspension_force()
	check(all_grounded, "all wheels touch the ground at rest")
	check(absf(body.global_position.y - 0.616) < 0.06, "rest height %s" % body.global_position.y)
	check(absf(body.linear_velocity.y) < 0.05, "no bouncing at rest: %s" % body.linear_velocity.y)
	check(absf(load_sum - MASS * 9.8) < MASS * 9.8 * 0.06, "suspension carries the weight: %s of %s" % [load_sum, MASS * 9.8])
	check(not body.can_sleep, "the wheels keep the body awake")
	var hit: Dictionary = wheels[0].get_ground_hit()
	check(hit.get("collider") == floor_body and hit.get("normal", Vector3.ZERO).is_equal_approx(Vector3.UP), "ground hit data")
	check(wheels[0].get_world_pose().origin.y > 0.3 and wheels[0].get_world_pose().origin.y < 0.4, "wheel pose is at the wheel radius: %s" % wheels[0].get_world_pose().origin)

	# Driving with the rear wheels (z > 0 is the back of the car, forward is -Z).
	for w in wheels:
		if w.position.z > 0:
			w.motor_torque = 500.0
	await frames(240)
	var v := body.linear_velocity
	var forward := -body.global_basis.z
	check(v.dot(forward) > 4.0, "accelerates forward: %s m/s" % v.dot(forward))
	check(absf(v.dot(body.global_basis.x)) < 0.4, "drives straight: sideways %s" % v.dot(body.global_basis.x))
	check(absf(body.angular_velocity.y) < 0.1, "no yaw while driving straight: %s" % body.angular_velocity.y)
	check(wheels[3].get_rpm() > 0.0 or wheels[2].get_rpm() > 0.0, "driven wheels turn forward")

	# Braking to a stop.
	for w in wheels:
		w.motor_torque = 0.0
		w.brake_torque = 2500.0
	await frames(300)
	check(body.linear_velocity.length() < 0.3, "brakes stop the car: %s m/s" % body.linear_velocity.length())
	check(forward.dot(body.linear_velocity) > -0.3, "the car does not roll backwards")
	body.queue_free()
	await frames(2)

	# Steering at speed: steer right (positive) turns clockwise seen from above.
	car = make_car(Vector3(0, 0.7, 0))
	body = car.body
	wheels = car.wheels
	await frames(60)
	body.linear_velocity = Vector3(0, 0, -8)
	for w in wheels:
		w.set_rpm(8.0 / w.radius * 60.0 / TAU)
		if w.position.z < 0:
			w.steer_angle = 15.0
	await frames(90)
	check(body.angular_velocity.y < -0.15, "steering right turns the car right: yaw rate %s" % body.angular_velocity.y)
	check(body.linear_velocity.length() > 5.0, "the car keeps most of its speed in the turn: %s" % body.linear_velocity.length())
	body.queue_free()
	await frames(2)

	# Sideways grip: a car that slides sideways is caught by the tyres.
	car = make_car(Vector3(0, 0.7, 0))
	body = car.body
	await frames(60)
	body.linear_velocity = Vector3(4, 0, 0)
	await frames(120)
	check(absf(body.linear_velocity.x) < 0.6, "sideways slide is stopped: %s" % body.linear_velocity.x)
	body.queue_free()
	await frames(2)

	# Parked on a slope with the brake on.
	floor_body.queue_free()
	await frames(2)
	var slope := make_floor(10.0)
	car = make_car(Vector3(0, 0.8, 0))
	body = car.body
	body.rotation.x = deg_to_rad(10.0)
	for w in car.wheels:
		w.brake_torque = 3000.0
	await frames(120)
	check(body.linear_velocity.length() < 0.25, "braked car holds on a 10 degree slope: %s m/s" % body.linear_velocity.length())
	body.queue_free()
	slope.queue_free()
	await frames(2)

	if "perf" in OS.get_cmdline_user_args():
		await _perf()

	print("checks: %d, failures: %d" % [_checks, _failures])
	print("RESULT: ", "PASS" if _failures == 0 else "FAIL")
	quit(0 if _failures == 0 else 1)


func _test_curve() -> void:
	var f := WheelFrictionCurve.make_forward()
	check(f.evaluate(0.0) == 0.0, "curve starts at 0")
	check(is_equal_approx(f.evaluate(f.extremum_slip), f.extremum_value), "curve peaks at the extremum")
	check(is_equal_approx(f.evaluate(f.asymptote_slip), f.asymptote_value), "curve reaches the asymptote")
	check(is_equal_approx(f.evaluate(5.0), f.asymptote_value), "curve stays at the asymptote")
	check(is_equal_approx(f.evaluate(-f.extremum_slip), f.extremum_value), "the sign of the slip does not matter")
	var rising := true
	var last := -1.0
	for i in 41:
		var value := f.evaluate(f.extremum_slip * i / 40.0)
		rising = rising and value >= last
		last = value
	check(rising, "curve rises up to the extremum")
	f.stiffness = 2.0
	check(is_equal_approx(f.evaluate(f.extremum_slip), 2.0), "stiffness scales the curve")
	var s := WheelFrictionCurve.make_sideways()
	check(s.extremum_slip == 0.2 and s.asymptote_slip == 0.5 and s.asymptote_value == 0.75, "sideways defaults are Unity's")


## Script cost per wheel: the same scene with the wheels' processing switched on and off.
func _perf() -> void:
	for count in [1, 10, 50]:
		var results := {}
		for mode in ["wheels on", "wheels off"]:
			var cars := []
			for i in count:
				cars.append(make_car(Vector3(i * 6.0 - count * 3.0, 0.8, 0)))
			await frames(60)
			for c in cars:
				for w in c.wheels:
					w.set_physics_process(mode == "wheels on")
					w.motor_torque = 200.0
			var start := Time.get_ticks_usec()
			await frames(120)
			results[mode] = (Time.get_ticks_usec() - start) / 120.0
			for c in cars:
				c.body.queue_free()
			await frames(2)
		var per_wheel: float = (results["wheels on"] - results["wheels off"]) / (count * 4.0)
		print("PERF cars=%d: %.0f us per frame with wheels, %.0f without, script cost %.1f us per wheel and frame" % [count, results["wheels on"], results["wheels off"], per_wheel])
