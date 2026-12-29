# Checks the distance reduction and the particle limit through the ratio each system really runs with.
#   godot --path tests/particles_bench res://budget_test.tscn
# Needs a renderer (Forward+, Mobile or Compatibility). Prints PASS or FAIL lines and quits with 0 or 1.
extends Node3D

const DISTANCES := [4.0, 12.0, 25.0, 60.0, 90.0, 150.0, 220.0, 400.0]
var systems: Array[GPUParticles3D] = []
var optout: GPUParticles3D
var failed := false

func _check(ok: bool, text: String) -> void:
	print(("PASS  " if ok else "FAIL  "), text)
	if not ok:
		failed = true

func _wait(frames: int) -> void:
	for i in frames:
		await get_tree().process_frame

# The smoothing takes about a second; wait until the values stand still.
func _settle() -> void:
	var last := -1.0
	for i in 40:
		await _wait(15)
		var sum := 0.0
		for s in systems:
			sum += s.get_applied_amount_ratio()
		if absf(sum - last) < 0.0005:
			return
		last = sum

func _total() -> float:
	var t := 0.0
	for s in systems:
		t += s.amount * s.get_applied_amount_ratio()
	return t + optout.amount * optout.get_applied_amount_ratio()

func _ready() -> void:
	var cam := Camera3D.new()
	cam.far = 1000.0
	add_child(cam)
	var mat := ParticleProcessMaterial.new()
	mat.gravity = Vector3.ZERO
	var mesh := QuadMesh.new()
	mesh.size = Vector2(0.1, 0.1)
	for i in DISTANCES.size():
		var p := GPUParticles3D.new()
		p.amount = 400
		p.lifetime = 2.0
		p.process_material = mat
		p.draw_pass_1 = mesh
		p.visibility_aabb = AABB(Vector3(-2, -2, -2), Vector3(4, 4, 4))
		p.position = Vector3(0, 0, -DISTANCES[i])
		p.amount_ratio = 0.5 if i == 0 else 1.0
		add_child(p)
		systems.append(p)
	optout = GPUParticles3D.new()
	optout.amount = 400
	optout.lifetime = 2.0
	optout.process_material = mat
	optout.draw_pass_1 = mesh
	optout.visibility_aabb = AABB(Vector3(-2, -2, -2), Vector3(4, 4, 4))
	optout.position = Vector3(3, 0, -300)
	optout.distance_reduction = false
	add_child(optout)
	await _wait(30)

	# 1. Everything off: the ratios are exactly what the developer set.
	RenderingServer.particles_set_distance_reduction_enabled(false)
	RenderingServer.particles_set_budget(0)
	await _settle()
	var same := true
	for s in systems:
		same = same and is_equal_approx(s.get_applied_amount_ratio(), s.amount_ratio)
	_check(same, "off: every ratio equals amount_ratio")

	# 2. Distance reduction.
	RenderingServer.particles_set_distance_reduction_range(30.0, 120.0, 0.15)
	RenderingServer.particles_set_distance_reduction_enabled(true)
	await _settle()
	var near: float = systems[0].get_applied_amount_ratio()
	var mid: float = systems[4].get_applied_amount_ratio()
	var far: float = systems[7].get_applied_amount_ratio()
	_check(is_equal_approx(near, 0.5), "distance: a system inside the start distance keeps its ratio (%.3f)" % near)
	_check(is_equal_approx(systems[1].get_applied_amount_ratio(), 1.0), "distance: 12 m keeps its ratio (%.3f)" % systems[1].get_applied_amount_ratio())
	_check(mid > 0.15 and mid < 0.95, "distance: 90 m is in between (%.3f)" % mid)
	_check(absf(far - 0.15) < 0.01, "distance: 400 m runs at the minimum ratio (%.3f)" % far)
	_check(is_equal_approx(optout.get_applied_amount_ratio(), 1.0), "distance: an opted-out system keeps its ratio (%.3f)" % optout.get_applied_amount_ratio())
	var prev := 2.0
	var monotonic := true
	for i in range(1, systems.size()):
		var r := systems[i].get_applied_amount_ratio()
		monotonic = monotonic and r <= prev + 0.001
		prev = r
	_check(monotonic, "distance: the ratio never rises with distance")

	# 3. The limit alone.
	RenderingServer.particles_set_distance_reduction_enabled(false)
	var expected_before := 0.0
	await _settle()
	for s in systems:
		expected_before += s.amount * s.amount_ratio
	expected_before += optout.amount
	var limit := int(expected_before * 0.4)
	RenderingServer.particles_set_budget(limit)
	await _settle()
	var total := _total()
	_check(absf(total - limit) / limit < 0.05, "limit: %d expected particles against a limit of %d (%.1f%%)" % [total, limit, 100.0 * total / limit])
	_check(systems[7].get_applied_amount_ratio() < systems[1].get_applied_amount_ratio(), "limit: the far system gives up more than the near one (%.3f against %.3f)" % [systems[7].get_applied_amount_ratio(), systems[1].get_applied_amount_ratio()])
	_check(is_equal_approx(optout.get_applied_amount_ratio(), 1.0), "limit: an opted-out system keeps its ratio")

	# 4. Limit lifted: back to the developer's values.
	RenderingServer.particles_set_budget(0)
	await _settle()
	same = true
	for s in systems:
		same = same and is_equal_approx(s.get_applied_amount_ratio(), s.amount_ratio)
	_check(same, "lifted: every ratio is back at amount_ratio")

	print("RESULT ", "FAIL" if failed else "PASS")
	get_tree().quit(1 if failed else 0)
