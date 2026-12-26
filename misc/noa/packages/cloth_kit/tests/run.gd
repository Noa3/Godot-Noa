extends SceneTree
## Checks of the Cloth Kit without a window (needs Jolt Physics, which Godot-Noa has built in):
##   godot --headless --path misc/noa/packages/cloth_kit -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.

var failures := 0
var holder: Node3D


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func settle(frames: int) -> void:
	for i in frames:
		await physics_frame


func pos(patch: ClothPatch3D, index: int) -> Vector3:
	return patch.get_point_position(index)


func cloth(shape: ClothPatch3D.Shape, size: Vector2, at: Vector3, edge: ClothPatch3D.Edge = ClothPatch3D.Edge.TOP) -> ClothPatch3D:
	var patch := ClothPatch3D.new()
	patch.shape = shape
	patch.size = size
	patch.pin_edge = edge
	patch.quality = ClothPatch3D.QualityChoice.MEDIUM
	patch.use_wind = true
	patch.position = at
	holder.add_child(patch)
	return patch


func _initialize() -> void:
	await process_frame
	holder = Node3D.new()
	root.add_child(holder)
	test_mesh()
	await test_curtain_hangs()
	await test_wind_pushes_flag()
	await test_pin_target_follows()
	await test_collides_with_sphere()
	await test_sleep_freezes()
	await test_quality_switch()
	await test_manager_budget()
	test_colliders()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(1 if failures > 0 else 0)


func test_mesh() -> void:
	for shape in [ClothMesh.Shape.FLAG, ClothMesh.Shape.CAPE, ClothMesh.Shape.CURTAIN, ClothMesh.Shape.SHEET]:
		var built := ClothMesh.build(shape, Vector2(1.0, 2.0), 0.1, 10000, 90.0 if shape == ClothMesh.Shape.CAPE else 0.0, 0.7 if shape == ClothMesh.Shape.CAPE else 1.0)
		check(built.columns == 11 and built.rows == 21, "grid size of shape %d is %dx%d" % [shape, built.columns, built.rows])
		var arrays := built.mesh.surface_get_arrays(0)
		var vertices: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
		var indices: PackedInt32Array = arrays[Mesh.ARRAY_INDEX]
		check(vertices.size() == 231, "vertex count of shape %d" % shape)
		check(indices.size() == 10 * 20 * 6, "index count of shape %d" % shape)
		var worst := 0
		for i in indices:
			worst = maxi(worst, i)
		check(worst == 230, "indices stay inside the vertices")
	var limited := ClothMesh.build(ClothMesh.Shape.CURTAIN, Vector2(2.0, 3.0), 0.01, 500, 0.0, 1.0)
	check(limited.columns * limited.rows <= 500, "point limit is kept (%d points)" % (limited.columns * limited.rows))
	check(limited.spacing > 0.01, "spacing grows with the limit")
	# Cape: the sides swing to -Z, the middle stays at z = 0; the bottom is narrower.
	var cape := ClothMesh.build(ClothMesh.Shape.CAPE, Vector2(1.0, 1.0), 0.1, 10000, 120.0, 0.6)
	var v: PackedVector3Array = cape.mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX]
	var top_left := v[0]
	var top_mid := v[5]
	var bottom_left := v[10 * 11]
	var bottom_right := v[10 * 11 + 10]
	check(absf(top_mid.z) < 1e-5 and top_left.z < -0.05, "cape curves to -Z (side z %.3f)" % top_left.z)
	check(absf(bottom_left.x - bottom_right.x) < 0.7 * 1.0 + 0.05, "cape narrows at the bottom (%.3f)" % absf(bottom_left.x - bottom_right.x))
	var flag := ClothMesh.build(ClothMesh.Shape.FLAG, Vector2(1.5, 1.0), 0.1, 10000)
	var fv: PackedVector3Array = flag.mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX]
	check(absf(fv[0].x) < 1e-5 and absf(fv[flag.columns - 1].x - 1.5) < 1e-4, "flag starts at the pole and points to +X")


func test_curtain_hangs() -> void:
	var patch := cloth(ClothPatch3D.Shape.CURTAIN, Vector2(1.0, 1.5), Vector3(0, 5, 0))
	await settle(5)
	check(patch.get_physics_rid().is_valid(), "the curtain has a physics body")
	check(patch.columns > 2 and patch.rows > 2, "the curtain has a grid")
	check(patch.get_pinned_indices().size() == patch.columns, "the top row is pinned (%d)" % patch.get_pinned_indices().size())
	await settle(150)
	var top := pos(patch, patch.columns / 2)
	var bottom := pos(patch, (patch.rows - 1) * patch.columns + patch.columns / 2)
	check(absf(top.y - 5.0) < 0.05, "pinned top stays at y = 5 (%.3f)" % top.y)
	var drop := top.y - bottom.y
	check(drop > 1.3 and drop < 1.8, "the curtain hangs down by about its height (%.3f of 1.5)" % drop)
	for i in patch.columns * patch.rows:
		var p := pos(patch, i)
		check(is_finite(p.x) and is_finite(p.y) and is_finite(p.z), "point %d is finite" % i)
		if failures > 5:
			break
	patch.queue_free()
	await settle(2)


func test_wind_pushes_flag() -> void:
	ClothSettings.manual_wind = Vector3.ZERO
	var calm := cloth(ClothPatch3D.Shape.FLAG, Vector2(1.5, 1.0), Vector3(-5, 5, 0), ClothPatch3D.Edge.LEFT)
	var windy := cloth(ClothPatch3D.Shape.FLAG, Vector2(1.5, 1.0), Vector3(5, 5, 0), ClothPatch3D.Edge.LEFT)
	windy.use_wind = true
	calm.use_wind = false
	# The wind's turbulence follows the wall clock (and a random phase), so it would make the result depend on
	# how busy the machine is. The physics steps themselves are fixed, so without it the result is the same every run.
	windy.turbulence = 0.0
	calm.turbulence = 0.0
	await settle(60)
	ClothSettings.manual_wind = Vector3(0, 0, 6)
	await settle(240)
	var tip := calm.columns - 1
	var calm_z := pos(calm, tip).z
	var windy_z := pos(windy, tip).z
	print("flag tip z: calm %.3f, windy %.3f" % [calm_z, windy_z])
	check(windy_z > calm_z + 0.2, "wind along +Z pushes the free edge of the flag (%.3f vs %.3f)" % [windy_z, calm_z])
	ClothSettings.manual_wind = Vector3.ZERO
	calm.queue_free()
	windy.queue_free()
	await settle(2)


func test_pin_target_follows() -> void:
	var pole := Node3D.new()
	pole.position = Vector3(0, 6, 0)
	holder.add_child(pole)
	var patch := ClothPatch3D.new()
	patch.shape = ClothPatch3D.Shape.CURTAIN
	patch.size = Vector2(1.0, 1.0)
	patch.quality = ClothPatch3D.QualityChoice.LOW
	patch.position = Vector3(0, 6, 0)
	holder.add_child(patch)
	patch.pin_target = patch.get_path_to(pole)
	await settle(5)
	patch.rebuild()
	await settle(30)
	var before := pos(patch, 0)
	pole.position += Vector3(3, 0, 0)
	await settle(60)
	var after := pos(patch, 0)
	check(after.x - before.x > 2.5, "the pinned edge follows its target by 3 m (moved %.3f)" % (after.x - before.x))
	patch.queue_free()
	pole.queue_free()
	await settle(2)


func test_collides_with_sphere() -> void:
	var ball := StaticBody3D.new()
	ball.collision_layer = ClothColliders3D.LAYER
	var shape := CollisionShape3D.new()
	var sphere := SphereShape3D.new()
	sphere.radius = 0.5
	shape.shape = sphere
	ball.add_child(shape)
	ball.position = Vector3(20, 0, 0)
	holder.add_child(ball)
	var sheet := cloth(ClothPatch3D.Shape.SHEET, Vector2(2.0, 2.0), Vector3(20, 1.5, 0), ClothPatch3D.Edge.NONE)
	sheet.use_wind = false
	await settle(240)
	var lowest := INF
	var min_distance := INF
	var top_y := -INF
	for i in sheet.columns * sheet.rows:
		var p := pos(sheet, i)
		lowest = minf(lowest, p.y)
		min_distance = minf(min_distance, p.distance_to(ball.global_position))
		top_y = maxf(top_y, p.y)
	print("sheet: lowest y %.3f, closest to ball centre %.3f" % [lowest, min_distance])
	check(min_distance > 0.42, "no point of the cloth is inside the ball (%.3f)" % min_distance)
	check(lowest < 0.2 and lowest > -1.0, "the edges of the sheet hang down round the ball (%.3f)" % lowest)
	sheet.queue_free()
	ball.queue_free()
	await settle(2)


func test_sleep_freezes() -> void:
	# A cloth without pins falls; put to sleep in mid-air it must stop where it is.
	var patch := cloth(ClothPatch3D.Shape.SHEET, Vector2(1.0, 1.0), Vector3(40, 50, 0), ClothPatch3D.Edge.NONE)
	patch.use_wind = false
	await settle(10)
	var last := patch.columns * patch.rows - 1
	var falling_a := pos(patch, last)
	await settle(10)
	var falling_b := pos(patch, last)
	check(falling_a.y - falling_b.y > 0.05, "the unpinned cloth falls (%.3f)" % (falling_a.y - falling_b.y))
	patch.sleep()
	check(not patch.is_awake(), "sleep() puts the cloth to sleep")
	await settle(2)
	var frozen := pos(patch, last)
	await settle(30)
	var still := pos(patch, last)
	check(frozen.distance_to(still) < 0.001, "a sleeping cloth does not move (%.5f)" % frozen.distance_to(still))
	patch.wake()
	await settle(30)
	var moved := pos(patch, last)
	check(still.y - moved.y > 0.1 and still.y - moved.y < 2.0, "a woken cloth falls on from where it was (%.4f lower, %.2f m from the start)" % [still.y - moved.y, still.distance_to(moved)])
	patch.queue_free()
	await settle(2)


func test_quality_switch() -> void:
	ClothSettings.set_quality(ClothSettings.Quality.LOW)
	var patch := ClothPatch3D.new()
	patch.size = Vector2(1.0, 1.0)
	holder.add_child(patch)
	patch.position = Vector3(60, 5, 0)
	await settle(3)
	var low := patch.columns * patch.rows
	ClothSettings.set_quality(ClothSettings.Quality.ULTRA)
	await settle(3)
	var ultra := patch.columns * patch.rows
	check(ultra > low * 3, "ULTRA has far more points than LOW (%d vs %d)" % [ultra, low])
	check(patch.simulation_precision == ClothSettings.PRECISION[ClothSettings.Quality.ULTRA], "simulation precision follows the quality")
	patch.quality = ClothPatch3D.QualityChoice.LOW
	await settle(3)
	check(patch.columns * patch.rows == low, "a cloth with its own quality ignores the project quality")
	ClothSettings.set_quality(ClothSettings.Quality.HIGH)
	patch.queue_free()
	await settle(2)


func test_manager_budget() -> void:
	var patches: Array[ClothPatch3D] = []
	for i in 5:
		var patch := cloth(ClothPatch3D.Shape.CURTAIN, Vector2(0.5, 0.5), Vector3(100 + i * 2, 5, 0))
		patch.use_wind = false
		patches.append(patch)
	patches[4].priority = 10
	await settle(3)
	var manager := ClothManager.instance
	check(manager != null, "the first cloth creates the ClothManager")
	var old_budget := ClothSettings.get_max_active()
	ClothSettings.set_max_active(2)
	manager.update(0.25)
	check(manager.get_active_count() == 2, "budget of 2 keeps 2 cloths awake (%d)" % manager.get_active_count())
	check(patches[4].is_awake(), "the cloth with priority 10 stays awake")
	ClothSettings.set_max_active(old_budget)
	manager.update(0.25)
	check(manager.get_active_count() == 5, "with a large budget all 5 are awake (%d)" % manager.get_active_count())
	for patch in patches:
		patch.queue_free()
	await settle(2)


func test_colliders() -> void:
	var skeleton := Skeleton3D.new()
	var names := ["Hips", "Spine", "Chest", "UpperChest", "Neck", "Head", "LeftUpperArm", "LeftLowerArm", "LeftHand"]
	var parents := [-1, 0, 1, 2, 3, 4, 3, 6, 7]
	var offsets := [Vector3(0, 1.0, 0), Vector3(0, 0.15, 0), Vector3(0, 0.15, 0), Vector3(0, 0.15, 0), Vector3(0, 0.1, 0), Vector3(0, 0.1, 0), Vector3(0.15, 0, 0), Vector3(0.3, 0, 0), Vector3(0.25, 0, 0)]
	for i in names.size():
		skeleton.add_bone(names[i])
		skeleton.set_bone_parent(i, parents[i])
		skeleton.set_bone_rest(i, Transform3D(Basis(), offsets[i]))
	skeleton.reset_bone_poses()
	holder.add_child(skeleton)
	var colliders := ClothColliders3D.new()
	colliders.build_on_ready = false
	holder.add_child(colliders)
	colliders.skeleton = colliders.get_path_to(skeleton)
	var count := colliders.build()
	check(count == 9 - 0, "a part for every bone that has a name in the table (%d)" % count)
	var capsules := 0
	var spheres := 0
	for attachment in colliders.get_bodies():
		var body := attachment.get_child(0) as AnimatableBody3D
		check(body.collision_layer == ClothColliders3D.LAYER, "shapes are on layer 20")
		var shape := (body.get_child(0) as CollisionShape3D).shape
		if shape is CapsuleShape3D:
			capsules += 1
		elif shape is SphereShape3D:
			spheres += 1
	check(capsules >= 6 and spheres >= 1, "capsules for limbs and trunk, a sphere for the head (%d, %d)" % [capsules, spheres])
	var arm := _find_child_named(skeleton, "ClothCollider_left_upper_arm").get_child(0) as CollisionShape3D
	var arm_shape := arm.shape as CapsuleShape3D
	check(absf(arm_shape.height - (0.3 + arm_shape.radius * 2.0)) < 0.01, "the upper arm capsule spans the bone (%.3f)" % arm_shape.height)
	check(absf(arm.transform.origin.x - 0.15) < 0.01, "the capsule is centred on the bone (%.3f)" % arm.transform.origin.x)
	colliders.clear()
	check(skeleton.get_child_count() == 0, "clear() removes the shapes")


func _find_child_named(node: Node, child_name: String) -> Node:
	return node.find_child(child_name, true, false)
