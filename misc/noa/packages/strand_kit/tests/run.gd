extends SceneTree
## Tests of the Strand Kit. Run: godot --headless --fixed-fps 60 --path misc/noa/packages/strand_kit -s tests/run.gd
## Prints "RESULT: PASS" or "RESULT: FAIL" and exits with 0 or 1.

var _failures := 0
var _checks := 0


func check(ok: bool, what: String) -> void:
	_checks += 1
	if not ok:
		_failures += 1
		print("FAIL: ", what)


func frames(count: int) -> void:
	for i in count:
		await physics_frame


func _initialize() -> void:
	if not ClassDB.class_exists("StrandSolver"):
		print("RESULT: SKIP (no strand_solver module)")
		quit(0)
		return
	await _run()
	print("RESULT: ", "PASS" if _failures == 0 else "FAIL", " (", _checks, " checks, ", _failures, " failed)")
	quit(1 if _failures > 0 else 0)


func _run() -> void:
	# A rope hanging from a node with a heavy free end stays at its length.
	var holder := Node3D.new()
	holder.position = Vector3(0, 5, 0)
	root.add_child(holder)
	var rope := StrandRope3D.new()
	rope.length = 3.0
	rope.segments = 24
	rope.end_weight = 100.0
	holder.add_child(rope)
	await frames(180)
	var pts := rope.get_points()
	check(pts.size() == 25, "rope has segments + 1 points")
	check(rope.get_max_strain() < 0.005, "heavy end does not stretch the rope (strain %f)" % rope.get_max_strain())
	check(absf(pts[24].y - (5.0 - 3.0)) < 0.05, "rope hangs straight down (end y %f)" % pts[24].y)
	check(pts[0].distance_to(Vector3(0, 5, 0)) < 1e-3, "start stays on the holder")
	holder.position = Vector3(2, 5, 0)
	await frames(10)
	check(rope.get_points()[0].distance_to(Vector3(2, 5, 0)) < 1e-3, "start follows the holder")
	check(rope.get_children(true).size() >= 1, "tube mesh child exists")

	# Released horizontally with a 20x end: the swing keeps the length (the case a joint chain cannot do).
	var swing_holder := Node3D.new()
	swing_holder.position = Vector3(30, 8, 0)
	root.add_child(swing_holder)
	var swing := StrandRope3D.new()
	swing.length = 3.0
	swing.end_weight = 20.0
	swing_holder.add_child(swing)
	await physics_frame
	swing.reset(Vector3.RIGHT)
	var peak := 0.0
	for i in 240:
		await physics_frame
		peak = maxf(peak, swing.get_max_strain())
	check(peak < 0.05, "horizontal release with a heavy end stays inextensible (peak strain %f)" % peak)

	# Both ends attached: a rope with slack sags and keeps both ends.
	var a := Node3D.new()
	a.position = Vector3(10, 4, 0)
	var b := Node3D.new()
	b.position = Vector3(14, 4, 0)
	root.add_child(a)
	root.add_child(b)
	var span := StrandRope3D.new()
	span.length = 4.6
	root.add_child(span)
	span.global_position = a.position
	span.end_node = span.get_path_to(b)
	span.reset()
	await frames(120)
	var sp := span.get_points()
	check(sp[sp.size() - 1].distance_to(b.position) < 1e-3, "end stays on its node")
	var low := 100.0
	for p in sp:
		low = minf(low, p.y)
	check(low < 3.4 and low > 2.0, "rope with slack sags between the ends (lowest y %f)" % low)
	check(span.get_max_strain() < 0.01, "sagging rope is not stretched (strain %f)" % span.get_max_strain())

	# A rope falling onto a sphere collider does not go through it.
	var ball := StaticBody3D.new()
	var cs := CollisionShape3D.new()
	var sphere := SphereShape3D.new()
	sphere.radius = 0.8
	cs.shape = sphere
	ball.add_child(cs)
	ball.position = Vector3(-10, 0, 0)
	ball.add_to_group(StrandColliders.DEFAULT_GROUP)
	root.add_child(ball)
	var drop := StrandRope3D.new()
	drop.length = 3.0
	drop.use_ground = true
	drop.ground_height = -5.0
	drop.position = Vector3(-10, 2.0, 0.1)
	root.add_child(drop)
	await frames(240)
	var dp := drop.get_points()
	var worst := 100.0
	for p in dp:
		worst = minf(worst, p.distance_to(ball.position))
	check(worst > 0.78, "rope stays outside the sphere (distance %f)" % worst)

	# Cloth pinned at the top edge hangs down and keeps its size.
	var cloth := StrandCloth3D.new()
	cloth.size = Vector2(2, 1.5)
	cloth.resolution = Vector2i(16, 12)
	cloth.position = Vector3(0, 20, 0)
	root.add_child(cloth)
	await frames(240)
	var cp := cloth.get_points()
	check(cp.size() == 16 * 12, "cloth has resolution.x * resolution.y points")
	var bottom := cp[11 * 16 + 8]
	check(absf(bottom.y - (20.0 - 1.5)) < 0.1, "cloth hangs down to its height (bottom y %f)" % bottom.y)
	check(cloth.get_max_strain() < 0.01, "cloth does not stretch (strain %f)" % cloth.get_max_strain())
	cloth.wind = Vector3(0, 0, 8)
	await frames(180)
	var blown := cloth.get_points()[11 * 16 + 8]
	check(blown.z > 0.2, "wind moves the cloth (z %f)" % blown.z)
