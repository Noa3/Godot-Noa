# Imports Car.prefab (a Rigidbody with two WheelColliders) and checks the result.
# Run: see docs/godot-noa/UNITY_PHYSICS_IMPORT.md (the Vehicle Kit is copied into the project first for the "kit" mode).
#   godot --headless --path <project> --import
#   godot --headless --path <project> -s check.gd -- kit      (addons/vehicle_kit installed)
#   godot --headless --path <project> -s check.gd -- nokit    (not installed)
extends SceneTree

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	var mode := "kit" if "kit" in OS.get_cmdline_user_args() else "nokit"
	var scene: PackedScene = load("res://Car.prefab")
	check(scene != null, "prefab imported")
	if scene == null:
		print("RESULT: FAIL")
		quit(1)
		return
	var car := scene.instantiate()
	var wheels: Array[Node] = car.find_children("WheelCollider3D", "", true, false)
	check(wheels.size() == 2, "two wheel nodes (%d)" % wheels.size())
	for w in wheels:
		check(w.has_meta("unity_wheel_collider"), "values kept in the meta")
		var meta: Dictionary = w.get_meta("unity_wheel_collider")
		check(is_equal_approx(meta["suspension_spring"], 50000.0), "meta spring")
		check(is_equal_approx(meta["forward_friction"]["extremum_value"], 1.5), "meta forward friction")
		check(w.position.is_equal_approx(Vector3(0, 0.2, -0.5)), "centre mirrored (%s)" % w.position)
		if mode == "kit":
			check(w.get_script() != null, "script set")
			check(is_equal_approx(w.suspension_distance, 0.25), "suspension distance")
			check(is_equal_approx(w.suspension_spring, 50000.0), "spring")
			check(is_equal_approx(w.suspension_damper, 3000.0), "damper")
			check(is_equal_approx(w.suspension_target_position, 0.4), "target position")
			check(is_equal_approx(w.mass, 18.0), "mass")
			check(is_equal_approx(w.wheel_damping_rate, 0.5), "damping rate")
			check(is_equal_approx(w.forward_friction.extremum_value, 1.5), "forward curve")
			check(is_equal_approx(w.forward_friction.stiffness, 2.0), "forward stiffness")
			check(is_equal_approx(w.sideways_friction.asymptote_value, 0.8), "sideways curve")
			check(w.get_script() != null and w.has_method("get_ground_hit"), "kit script is the wheel collider")
		else:
			check(w.get_script() == null, "no script without the kit")
	var radii := []
	for w in wheels:
		radii.append(w.get_meta("unity_wheel_collider")["radius"])
	radii.sort()
	check(radii.size() == 2 and is_equal_approx(radii[0], 0.35) and is_equal_approx(radii[1], 0.4), "radii kept per wheel (%s)" % str(radii))
	check(car is RigidBody3D, "root is a RigidBody3D")
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	car.free()
	quit(0 if failures == 0 else 1)
