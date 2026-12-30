extends Node2D
# Checks VirtualCamera2D and CameraBrain2D (follow, dead zone, damping, look-ahead, confine, blend, shake)
# and the combination with PixelPerfectCamera2D. Prints "RESULT PASS" or "RESULT FAIL" and quits.

var failures := 0
var camera: Camera2D
var brain: CameraBrain2D
var target: Node2D
var world: Node2D  # Inside a SubViewport of fixed size 640x360, so the checks do not depend on the window.


func check(name: String, ok: bool, detail := "") -> void:
	print(("ok   " if ok else "FAIL ") + name + ("  " + detail if detail != "" else ""))
	if not ok:
		failures += 1


func frames(n: int) -> void:
	for i in n:
		await get_tree().process_frame


func make_vcam(priority: int, pos := Vector2.ZERO) -> VirtualCamera2D:
	var v := VirtualCamera2D.new()
	v.priority = priority
	v.position = pos
	world.add_child(v)
	return v


func _ready() -> void:
	var sub := SubViewport.new()
	sub.size = Vector2i(640, 360)
	add_child(sub)
	world = Node2D.new()
	sub.add_child(world)
	camera = Camera2D.new()
	world.add_child(camera)
	brain = CameraBrain2D.new()
	brain.default_blend_time = 1.0
	brain.default_blend_style = CameraBrain2D.BLEND_LINEAR
	camera.add_child(brain)
	target = Node2D.new()
	world.add_child(target)
	await frames(1)
	await run()
	print("RESULT ", "PASS" if failures == 0 else "FAIL")
	get_tree().quit(0 if failures == 0 else 1)


func run() -> void:
	# --- Follow without damping snaps to target + offset.
	var a := make_vcam(10)
	target.position = Vector2(100, 50)
	a.follow = a.get_path_to(target)
	a.follow_offset = Vector2(0, -20)
	await frames(3)
	check("follow snaps to target + offset", camera.global_position.is_equal_approx(Vector2(100, 30)), str(camera.global_position))
	check("first picture is a cut", not brain.is_blending())
	check("brain reports the camera", brain.get_active_camera() == a)

	# --- Dead zone: movement inside is ignored, outside only as far as needed.
	a.follow_offset = Vector2.ZERO
	a.dead_zone = Vector2(20, 10)
	a.snap_to_target()
	await frames(2)
	target.position += Vector2(15, 5)
	await frames(2)
	check("target inside dead zone does not move the camera", camera.global_position.is_equal_approx(Vector2(100, 50)), str(camera.global_position))
	target.position += Vector2(30, 0)
	await frames(2)
	check("target outside dead zone drags the camera", camera.global_position.is_equal_approx(Vector2(125, 50)), str(camera.global_position))
	a.dead_zone = Vector2.ZERO

	# --- Damping: after one time constant about 63 percent of the distance is closed (60 fps).
	a.follow_damping = 0.5
	a.snap_to_target()
	target.position = Vector2(0, 0)
	await frames(2)
	var start_x := camera.global_position.x
	target.position = Vector2(start_x + 100.0, 0)
	await frames(30)
	var closed := (camera.global_position.x - start_x) / 100.0
	check("damping closes ~63 percent in one time constant", absf(closed - 0.632) < 0.03, "closed=%.3f" % closed)
	a.follow_damping = 0.0

	# --- Look ahead: a target moving at 100 px/s is led by 100 * time.
	a.look_ahead_time = 0.5
	a.look_ahead_smoothing = 0.1
	a.snap_to_target()
	target.position = Vector2.ZERO
	await frames(2)
	for i in 60:
		target.position.x += 100.0 / 60.0
		await frames(1)
	var lead := camera.global_position.x - target.position.x
	check("look ahead leads a moving target", absf(lead - 50.0) < 3.0, "lead=%.2f" % lead)
	a.look_ahead_time = 0.0

	# --- Confine: the view (640x360 / zoom) stays inside the rectangle.
	a.confine_enabled = true
	a.confine_rect = Rect2(0, 0, 1000, 600)
	target.position = Vector2(0, 0)
	a.snap_to_target()
	await frames(2)
	check("confine clamps to the view center", camera.global_position.is_equal_approx(Vector2(320, 180)), str(camera.global_position))
	a.zoom = 2.0
	await frames(2)
	check("zoom shrinks the view and the clamp", camera.global_position.is_equal_approx(Vector2(160, 90)) and is_equal_approx(camera.zoom.x, 2.0), str(camera.global_position))
	target.position = Vector2(5000, 5000)
	await frames(2)
	check("confine clamps at the far corner", camera.global_position.is_equal_approx(Vector2(840, 510)), str(camera.global_position))
	a.confine_enabled = false
	a.zoom = 1.0

	# --- Blend: a higher priority camera takes over with a linear blend, zoom on a log scale.
	a.follow = NodePath()
	a.position = Vector2(0, 0)
	a.zoom = 1.0
	await frames(2)
	var b := make_vcam(20, Vector2(400, 0))
	b.zoom = 4.0
	var changed := [0]
	brain.camera_changed.connect(func(_c): changed[0] += 1)
	await frames(1)
	check("blend starts", brain.is_blending() and changed[0] == 1)
	await frames(29)
	var mid := brain.get_blend_progress()
	var expect_x := 400.0 * mid
	check("blend position is linear", absf(camera.global_position.x - expect_x) < 12.0 and mid > 0.4 and mid < 0.6, "x=%.1f progress=%.2f" % [camera.global_position.x, mid])
	var expect_zoom := exp(lerpf(log(1.0), log(4.0), mid))
	check("blend zoom is on a log scale", absf(camera.zoom.x - expect_zoom) < 0.15, "zoom=%.2f expected=%.2f" % [camera.zoom.x, expect_zoom])
	await frames(40)
	check("blend ends on the new camera", not brain.is_blending() and camera.global_position.is_equal_approx(Vector2(400, 0)) and is_equal_approx(camera.zoom.x, 4.0), str(camera.global_position))

	# --- Cut: a camera with blend style cut switches at once.
	var c := make_vcam(30, Vector2(-200, 50))
	c.blend_style = 0
	await frames(2)
	check("cut switches at once", not brain.is_blending() and camera.global_position.is_equal_approx(Vector2(-200, 50)), str(camera.global_position))
	c.active = false
	b.active = false
	c.queue_free()
	b.queue_free()
	await frames(2)
	check("falls back to the lower priority camera", brain.get_active_camera() == a)
	brain.cut()
	await frames(2)

	# --- Shake: displaces the shown camera, fades out, leaves the virtual camera untouched.
	a.zoom = 1.0
	a.position = Vector2(10, 10)
	await frames(2)
	var rest := camera.global_position
	a.shake(20.0, 0.5)
	await frames(5)
	check("shake moves the camera", a.is_shaking() and not camera.global_position.is_equal_approx(rest))
	check("shake leaves the virtual camera alone", a.global_position.is_equal_approx(Vector2(10, 10)))
	await frames(40)
	check("shake ends", not a.is_shaking() and camera.global_position.is_equal_approx(rest))

	# --- Pixel perfect on top: whole-number zoom and positions on whole screen pixels while following smoothly.
	var pp := PixelPerfectCamera2D.new()
	pp.reference_resolution = Vector2i(320, 180)
	camera.add_child(pp)
	a.follow = a.get_path_to(target)
	a.follow_damping = 0.2
	a.snap_to_target()
	target.position = Vector2.ZERO
	await frames(3)
	var all_snapped := true
	var worst := 0.0
	for i in 90:
		target.position.x += 1.37
		target.position.y += 0.61
		await frames(1)
		var z := camera.zoom.x
		var p := camera.global_position * z
		var err := maxf(absf(p.x - roundf(p.x)), absf(p.y - roundf(p.y)))
		worst = maxf(worst, err)
		if err > 0.001:
			all_snapped = false
	check("pixel perfect keeps whole screen pixels while following", all_snapped and is_equal_approx(camera.zoom.x, 2.0), "worst=%.4f zoom=%.2f" % [worst, camera.zoom.x])
	await frames(120)
	check("pixel perfect still reaches the target (no drift)", camera.global_position.distance_to(target.position) < 1.0, "off by %.2f" % camera.global_position.distance_to(target.position))
