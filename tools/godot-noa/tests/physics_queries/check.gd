extends SceneTree
## Checks PhysicsQueries (3D) and PhysicsQueries2D from the unity_api module against small scenes.
## Run: godot --headless --fixed-fps 60 --path tools/godot-noa/tests/physics_queries -s check.gd
## Prints "RESULT: PASS" or "RESULT: FAIL" and exits with 0 or 1.

var _failures := 0
var _checks := 0


func check(ok: bool, what: String) -> void:
	_checks += 1
	if not ok:
		_failures += 1
		print("FAIL: ", what)


func approx(a: float, b: float, tolerance := 0.05) -> bool:
	return absf(a - b) <= tolerance


func make_box3(pos: Vector3, size: Vector3, layer: int) -> StaticBody3D:
	var body := StaticBody3D.new()
	body.collision_layer = layer
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = size
	shape.shape = box
	body.add_child(shape)
	root.add_child(body)
	body.global_position = pos
	return body


func make_box2(pos: Vector2, size: Vector2, layer: int) -> StaticBody2D:
	var body := StaticBody2D.new()
	body.collision_layer = layer
	var shape := CollisionShape2D.new()
	var rect := RectangleShape2D.new()
	rect.size = size
	shape.shape = rect
	body.add_child(shape)
	root.add_child(body)
	body.global_position = pos
	return body


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	# 3D: two walls in front of the origin, 1 m thick, faces at z = -4.5 and z = -9.5.
	var near_wall := make_box3(Vector3(0, 0, -5), Vector3(4, 4, 1), 1)
	var far_wall := make_box3(Vector3(0, 0, -10), Vector3(4, 4, 1), 1 << 4)
	var ignored := make_box3(Vector3(20, 0, -5), Vector3(4, 4, 1), 1 << 2)
	var trigger := Area3D.new()
	var trigger_shape := CollisionShape3D.new()
	var trigger_box := BoxShape3D.new()
	trigger_box.size = Vector3(2, 2, 1)
	trigger_shape.shape = trigger_box
	trigger.add_child(trigger_shape)
	root.add_child(trigger)
	trigger.global_position = Vector3(-20, 0, -2)

	# 2D: two walls to the right of the origin, 20 px thick, faces at x = 90 and x = 190.
	var near2 := make_box2(Vector2(100, 1000), Vector2(20, 200), 1)
	var far2 := make_box2(Vector2(200, 1000), Vector2(20, 200), 1 << 4)

	await physics_frame
	await physics_frame
	_test_3d(near_wall, far_wall, ignored, trigger)
	_test_2d(near2, far2)

	print("checks: %d, failures: %d" % [_checks, _failures])
	print("RESULT: ", "PASS" if _failures == 0 else "FAIL")
	quit(0 if _failures == 0 else 1)


func _test_3d(near_wall: Node3D, far_wall: Node3D, ignored: Node3D, trigger: Area3D) -> void:
	var down := Vector3(0, 0, -1)
	var hit := PhysicsQueries.raycast(root, Vector3.ZERO, down)
	check(not hit.is_empty(), "raycast hits")
	check(hit.get("collider") == near_wall, "raycast collider is the near wall")
	check(approx(hit.get("distance", -1.0), 4.5), "raycast distance %s" % hit.get("distance"))
	check(hit.get("normal", Vector3.ZERO).is_equal_approx(Vector3(0, 0, 1)), "raycast normal")
	check(hit.get("position", Vector3.ZERO).is_equal_approx(Vector3(0, 0, -4.5)), "raycast position")
	check(approx(PhysicsQueries.raycast(root, Vector3.ZERO, Vector3(0, 0, -10)).get("distance", -1.0), 4.5), "direction is normalized")
	check(PhysicsQueries.raycast(root, Vector3.ZERO, down, 4.0).is_empty(), "max_distance stops the ray")
	check(PhysicsQueries.raycast(root, Vector3.ZERO, Vector3(1, 0, 0)).is_empty(), "ray into the empty side")

	var all := PhysicsQueries.raycast_all(root, Vector3.ZERO, down)
	check(all.size() == 2, "raycast_all returns 2 hits, got %d" % all.size())
	if all.size() == 2:
		check(all[0].collider == near_wall and all[1].collider == far_wall, "raycast_all is sorted by distance")
		check(approx(all[1].distance, 9.5), "raycast_all far distance %s" % all[1].distance)

	check(PhysicsQueries.raycast(root, Vector3.ZERO, down, INF, 1 << 4).get("collider") == far_wall, "layer mask picks the far wall")
	check(PhysicsQueries.raycast_all(root, Vector3.ZERO, down, INF, 0).is_empty(), "empty layer mask hits nothing")
	check(PhysicsQueries.linecast(root, Vector3.ZERO, Vector3(0, 0, -4)).is_empty(), "linecast ends before the wall")
	check(PhysicsQueries.linecast(root, Vector3.ZERO, Vector3(0, 0, -6)).get("collider") == near_wall, "linecast through the wall")

	# Layer 2 is left out by default; triggers can be skipped.
	var to_ignored := Vector3(20, 0, 0)
	check(PhysicsQueries.raycast(root, to_ignored, down).is_empty(), "default mask leaves out layer 2")
	check(PhysicsQueries.raycast(root, to_ignored, down, INF, PhysicsQueries.ALL_LAYERS).get("collider") == ignored, "ALL_LAYERS includes layer 2")
	var to_trigger := Vector3(-20, 0, 0)
	check(PhysicsQueries.raycast(root, to_trigger, down).get("collider") == trigger, "ray hits a trigger")
	check(PhysicsQueries.raycast(root, to_trigger, down, INF, PhysicsQueries.DEFAULT_RAYCAST_LAYERS, false).is_empty(), "include_triggers = false skips it")

	# Shape casts: a sphere of radius 0.5 stops when its center is at z = -4.
	var sphere := PhysicsQueries.sphere_cast(root, Vector3.ZERO, 0.5, down)
	check(not sphere.is_empty() and sphere.collider == near_wall, "sphere_cast hits the near wall")
	check(approx(sphere.get("distance", -1.0), 4.0, 0.1), "sphere_cast distance %s" % sphere.get("distance"))
	check(sphere.get("normal", Vector3.ZERO).dot(Vector3(0, 0, 1)) > 0.9, "sphere_cast normal %s" % sphere.get("normal"))
	check(approx(sphere.get("position", Vector3.ZERO).z, -4.5, 0.1), "sphere_cast contact point %s" % sphere.get("position"))
	var sphere_all := PhysicsQueries.sphere_cast_all(root, Vector3.ZERO, 0.5, down)
	check(sphere_all.size() == 2, "sphere_cast_all returns 2 hits, got %d" % sphere_all.size())
	check(PhysicsQueries.box_cast(root, Vector3.ZERO, Vector3(0.5, 0.5, 0.5), down).get("collider") == near_wall, "box_cast")
	check(PhysicsQueries.capsule_cast(root, Vector3(0, -0.5, 0), Vector3(0, 0.5, 0), 0.25, down).get("collider") == near_wall, "capsule_cast")
	check(PhysicsQueries.sphere_cast(root, Vector3(0, 10, 0), 0.5, down).is_empty(), "sphere_cast above the walls")

	# Overlaps report each collision object once.
	var inside := PhysicsQueries.overlap_sphere(root, Vector3(0, 0, -5), 1.0)
	check(inside.size() == 1 and inside[0] == near_wall, "overlap_sphere")
	check(PhysicsQueries.overlap_sphere(root, Vector3(0, 0, -7.5), 0.4).is_empty(), "overlap_sphere between the walls")
	check(PhysicsQueries.overlap_box(root, Vector3(0, 0, -7.5), Vector3(3, 3, 3)).size() == 2, "overlap_box finds both walls")
	check(PhysicsQueries.overlap_capsule(root, Vector3(0, 0, -4), Vector3(0, 0, -6), 0.3).size() == 1, "overlap_capsule")
	check(PhysicsQueries.check_sphere(root, Vector3(0, 0, -5), 0.5, PhysicsQueries.ALL_LAYERS), "check_sphere true")
	check(not PhysicsQueries.check_sphere(root, Vector3.ZERO, 0.5, PhysicsQueries.ALL_LAYERS), "check_sphere false")
	check(PhysicsQueries.check_box(root, Vector3(0, 0, -5), Vector3(0.5, 0.5, 0.5)), "check_box")
	check(PhysicsQueries.check_capsule(root, Vector3(0, 0, -4), Vector3(0, 0, -6), 0.3), "check_capsule")

	# Closest point.
	check(PhysicsQueries.closest_point(Vector3.ZERO, near_wall).is_equal_approx(Vector3(0, 0, -4.5)), "closest_point outside: %s" % PhysicsQueries.closest_point(Vector3.ZERO, near_wall))
	check(PhysicsQueries.closest_point(Vector3(10, 0, -5), near_wall).is_equal_approx(Vector3(2, 0, -5)), "closest_point to the side")
	check(PhysicsQueries.closest_point(Vector3(0, 0, -5), near_wall).is_equal_approx(Vector3(0, 0, -5)), "closest_point inside returns the point")


func _test_2d(near_wall: Node2D, far_wall: Node2D) -> void:
	var right := Vector2(1, 0)
	var o := Vector2(0, 1000)
	var hit := PhysicsQueries2D.raycast(root, o, right)
	check(not hit.is_empty() and hit.collider == near_wall, "2D raycast hits the near wall")
	check(approx(hit.get("distance", -1.0), 90.0, 0.5), "2D raycast distance %s" % hit.get("distance"))
	check(hit.get("normal", Vector2.ZERO).is_equal_approx(Vector2(-1, 0)), "2D raycast normal")
	check(PhysicsQueries2D.raycast(root, o, right, 80).is_empty(), "2D distance limit")
	check(approx(PhysicsQueries2D.raycast(root, o, right, 100).get("fraction", -1.0), 0.9, 0.01), "2D fraction")
	check(PhysicsQueries2D.raycast(root, o, Vector2(0, 1)).is_empty(), "2D ray into the empty side")

	var all := PhysicsQueries2D.raycast_all(root, o, right)
	check(all.size() == 2, "2D raycast_all returns 2 hits, got %d" % all.size())
	if all.size() == 2:
		check(all[0].collider == near_wall and all[1].collider == far_wall, "2D raycast_all is sorted")
	check(PhysicsQueries2D.raycast(root, o, right, INF, 1 << 4).get("collider") == far_wall, "2D layer mask")
	check(PhysicsQueries2D.linecast(root, o, o + Vector2(80, 0)).is_empty(), "2D linecast ends before the wall")
	check(PhysicsQueries2D.linecast(root, o, o + Vector2(150, 0)).get("collider") == near_wall, "2D linecast through the wall")

	var circle := PhysicsQueries2D.circle_cast(root, o, 10, right)
	check(not circle.is_empty() and circle.collider == near_wall, "circle_cast hits")
	check(approx(circle.get("distance", -1.0), 80.0, 1.0), "circle_cast distance %s" % circle.get("distance"))
	check(PhysicsQueries2D.circle_cast_all(root, o, 10, right).size() == 2, "circle_cast_all returns both walls")
	check(PhysicsQueries2D.box_cast(root, o, Vector2(20, 20), 0, right).get("collider") == near_wall, "box_cast")
	check(PhysicsQueries2D.box_cast(root, o + Vector2(0, 500), Vector2(20, 20), 0, right).is_empty(), "box_cast misses")

	check(PhysicsQueries2D.overlap_point(root, o + Vector2(100, 0)).size() == 1, "overlap_point inside")
	check(PhysicsQueries2D.overlap_point(root, o).is_empty(), "overlap_point outside")
	check(PhysicsQueries2D.overlap_circle(root, o + Vector2(75, 0), 20).size() == 1, "overlap_circle")
	check(PhysicsQueries2D.overlap_circle(root, o, 20).is_empty(), "overlap_circle outside")
	check(PhysicsQueries2D.overlap_box(root, o + Vector2(100, 0), Vector2(10, 10), 45).size() == 1, "overlap_box")
	check(PhysicsQueries2D.overlap_area(root, o + Vector2(50, -50), o + Vector2(95, 50)).size() == 1, "overlap_area")
	check(PhysicsQueries2D.overlap_area(root, o + Vector2(-50, -50), o + Vector2(50, 50)).is_empty(), "overlap_area outside")
