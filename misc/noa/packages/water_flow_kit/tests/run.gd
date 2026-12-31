extends SceneTree
## Checks of the Water Flow Kit without a window:
##   godot --headless --path misc/noa/packages/water_flow_kit -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func near(a: float, b: float, tolerance: float) -> bool:
	return absf(a - b) <= tolerance


func _initialize() -> void:
	_manning()
	_profile()
	_mill()
	await _node()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL")
	quit(0 if failures == 0 else 1)


func _manning() -> void:
	# worked case: n = 0.035, S = 1 %, q = 1 m2/s: v = (0.1 / 0.035)^0.6 = 1.8768 m/s, depth 0.5328 m
	var v := WaterFlow.speed(0.01, 0.035, 1.0, 10.0, 10.0)
	check(near(v, pow(0.1 / 0.035, 0.6), 1e-9), "Manning speed, got %f" % v)
	check(near(WaterFlow.depth(v, 1.0), 0.5328, 0.001), "depth by continuity")
	# the same depth from the formula depth = (q n / sqrt(S))^0.6
	check(near(WaterFlow.depth(v, 1.0), pow(1.0 * 0.035 / sqrt(0.01), 0.6), 1e-9), "depth from the closed form")
	# steeper is faster, rougher is slower, more water is faster
	check(WaterFlow.speed(0.04, 0.045, 0.2) > WaterFlow.speed(0.01, 0.045, 0.2), "steeper water is faster")
	check(WaterFlow.speed(0.02, 0.1, 0.2) < WaterFlow.speed(0.02, 0.03, 0.2), "rougher bed is slower")
	check(WaterFlow.speed(0.02, 0.045, 0.4) > WaterFlow.speed(0.02, 0.045, 0.1), "more water is faster")
	# water never stands, and has a ceiling
	check(near(WaterFlow.speed(0.0, 0.045, 0.3, 0.6, 4.0), 0.3 / 0.6, 1e-9), "level water: q / max depth")
	check(near(WaterFlow.speed(-0.05, 0.045, 0.3, 0.6, 4.0), 0.5, 1e-9), "uphill water is level water")
	check(WaterFlow.speed(5.0, 0.03, 5.0, 0.6, 4.0) == 4.0, "ceiling")
	check(WaterFlow.speed(0.02, 0.045, 0.0) == 0.0, "no water, no speed")
	# the inverse
	for q in [0.1, 0.5, 2.0]:
		for target in [0.6, 1.5, 3.0]:
			var s := WaterFlow.slope_for_speed(target, 0.045, q)
			check(near(WaterFlow.speed(s, 0.045, q, 100.0, 100.0), target, 1e-6), "slope_for_speed round trip q=%f v=%f" % [q, target])
	# Froude: 2 m/s over 0.1 m is a torrent, 0.3 m/s over 0.6 m is calm
	check(WaterFlow.froude(2.0, 0.1) > 1.5 and WaterFlow.froude(0.3, 0.6) < 0.2, "froude numbers")
	check(WaterFlow.foam_amount(0.2) == 0.0 and WaterFlow.foam_amount(2.0) == 1.0 and WaterFlow.foam_amount(0.85) > 0.3 and WaterFlow.foam_amount(0.85) < 0.7, "foam amount")
	check(near(WaterFlow.texture_speed(2.0, 4.0), 0.5, 1e-9), "texture speed")


func _line(heights: Array, spacing: float) -> PackedVector3Array:
	var points := PackedVector3Array()
	for i in heights.size():
		points.append(Vector3(i * spacing, heights[i], 0.0))
	return points


func _profile() -> void:
	# a straight line with a constant fall of 2 %: constant speed, equal to the closed form
	var heights := []
	for i in 51:
		heights.append(-0.02 * i * 2.0)
	var p := FlowProfile.build(_line(heights, 2.0), 2.0, 0.6, 0.045)
	check(near(p.length, 100.0, 0.05), "length")
	var per_metre := 0.6 / 2.0
	var expected := WaterFlow.speed(0.02, 0.045, per_metre)
	check(near(p.sample(50.0)["speed"], expected, 1e-3), "constant slope gives the closed form speed (%f vs %f)" % [p.sample(50.0)["speed"], expected])
	check(near(p.sample(50.0)["slope"], 0.02, 1e-4), "slope measured")
	check(near(p.travel_time(0.0, 100.0), 100.0 / expected, 0.3), "travel time, got %f" % p.travel_time(0.0, 100.0))
	check(near(p.mean_speed(), expected, 0.01), "mean speed")
	check(near(p.travel_time(100.0, 0.0), p.travel_time(0.0, 100.0), 1e-6), "travel time is symmetric in its arguments")
	check(near((p.sample(10.0)["direction"] as Vector3).dot(Vector3.RIGHT), 1.0, 0.01) or (p.sample(10.0)["direction"] as Vector3).x > 0.99, "direction along the line")
	# a step: level, a drop of 3 m over 6 m, level. Fast and shallow at the drop, slow and deep before and after, with foam only there
	var step := []
	for i in 60:
		var x := float(i) * 2.0
		step.append(0.0 if x < 50.0 else (-3.0 * clampf((x - 50.0) / 6.0, 0.0, 1.0)))
	var q := FlowProfile.build(_line(step, 2.0), 3.0, 0.5, 0.045, 4.0)
	var before := q.sample(20.0)
	var drop := q.sample(53.0)
	var after := q.sample(100.0)
	check(drop["speed"] > 3.0 * before["speed"], "the drop is much faster (%f vs %f)" % [drop["speed"], before["speed"]])
	check(drop["depth"] < before["depth"] * 0.5, "and shallower")
	check(drop["foam"] > 0.9 and before["foam"] < 0.1 and after["foam"] < 0.1, "foam only at the drop")
	check(near(before["speed"], after["speed"], 1e-4), "level reaches match")
	# a narrower place is faster
	var narrow := Curve.new()
	narrow.add_point(Vector2(0.0, 1.0))
	narrow.add_point(Vector2(0.5, 0.4))
	narrow.add_point(Vector2(1.0, 1.0))
	var flat := []
	for i in 51:
		flat.append(-0.01 * i * 2.0)
	var n := FlowProfile.build(_line(flat, 2.0), 4.0, 0.8, 0.045, 6.0, 1.0, 0.6, 4.0, narrow)
	check(n.sample(50.0)["speed"] > n.sample(2.0)["speed"] * 1.2, "the narrow part is faster (%f vs %f)" % [n.sample(50.0)["speed"], n.sample(2.0)["speed"]])
	check(near(n.sample(50.0)["width"], 4.0 * 0.4, 0.05), "width follows the profile")
	# nearest point
	var near_info := p.nearest(Vector3(30.0, 5.0, 3.0))
	check(near(near_info["offset"], 30.0, 0.5) and near(near_info["distance"], sqrt(25.0 + 9.0 + 0.0) , 1.5), "nearest point on the line")
	# degenerate input
	check(not FlowProfile.build(PackedVector3Array([Vector3.ZERO]), 1.0, 1.0, 0.04).is_valid(), "one point is no river")
	check(not FlowProfile.build(PackedVector3Array([Vector3.ZERO, Vector3.ZERO]), 1.0, 1.0, 0.04).is_valid(), "zero length is no river")
	check(FlowProfile.new().sample(1.0)["speed"] == 0.0 and FlowProfile.new().travel_time(0.0, 1.0) == 0.0, "empty profile answers zero")


func _mill() -> void:
	var race := MillRace.new(1.0, 0.2, 1.0, 1.5)
	check(near(race.jet_speed(), 0.95 * sqrt(2.0 * 9.81), 1e-9), "jet speed")
	check(near(race.gate_opening(), 0.2 / (0.61 * 1.0 * race.jet_speed()), 1e-9), "gate opening")
	check(near(race.rpm(), 0.45 * race.jet_speed() / (TAU * 1.5) * 60.0, 1e-9), "rpm")
	check(near(race.angular_speed(), race.rpm() * TAU / 60.0, 1e-9), "angular speed")
	check(near(race.gross_power_kw(), 9.81 * 0.2 * 1.0, 1e-9) and near(race.shaft_power_kw(), race.gross_power_kw() * 0.3, 1e-9), "power")
	check(MillRace.new(0.0, 0.2, 1.0, 1.5).rpm() == 0.0 and MillRace.new(0.0, 0.2, 1.0, 1.5).gate_opening() == 0.0, "no head, no wheel")
	check(MillRace.new(2.0, 0.2, 1.0, 1.5).rpm() > race.rpm(), "more fall turns it faster")


func _node() -> void:
	var holder := Node3D.new()
	root.add_child(holder)
	var river := FlowPath3D.new()
	river.width_m = 4.0
	river.discharge_m3s = 0.8
	var curve := Curve3D.new()
	curve.add_point(Vector3(0.0, 0.0, 0.0))
	curve.add_point(Vector3(50.0, -1.0, 0.0))
	curve.add_point(Vector3(100.0, -2.0, 0.0))
	river.curve = curve
	river.position = Vector3(10.0, 5.0, 20.0)
	holder.add_child(river)
	await process_frame
	check(near(river.get_length(), 100.0, 0.5), "river length %f" % river.get_length())
	var expected := WaterFlow.speed(0.02, 0.045, 0.8 / 4.0)
	check(near(river.speed_at_offset(50.0), expected, 0.01), "river speed %f vs %f" % [river.speed_at_offset(50.0), expected])
	# velocity at a world position: along the line (+x), the speed in the middle, a quarter at the bank, zero beyond
	var middle := river.to_global(Vector3(40.0, -0.8, 0.0))
	var v := river.velocity_at(middle)
	check(v.x > 0.0 and absf(v.z) < 1e-3 and near(v.length(), river.speed_at_offset(40.0), 0.02), "velocity in the middle %s" % str(v))
	var bank := river.velocity_at(river.to_global(Vector3(40.0, -0.8, 1.9)))
	check(bank.length() > 0.2 * v.length() and bank.length() < 0.5 * v.length(), "slower at the bank")
	check(river.velocity_at(river.to_global(Vector3(40.0, -0.8, 6.0))) == Vector3.ZERO, "no flow far from the river")
	check(river.flow_info_at(river.to_global(Vector3(40.0, -0.8, 6.0))).is_empty(), "no info far from the river")
	# a turned node: the velocity turns with it
	river.rotation.y = PI * 0.5
	var turned := river.velocity_at(river.to_global(Vector3(40.0, -0.8, 0.0)))
	check(absf(turned.x) < 1e-3 and absf(turned.z) > 0.2, "velocity turns with the node, got %s" % str(turned))
	river.rotation.y = 0.0
	# settings rebuild the profile
	river.discharge_m3s = 3.2
	check(river.speed_at_offset(50.0) > expected * 1.3, "more water, faster")
	river.curve = null
	check(river.get_length() == 0.0 and river.velocity_at(Vector3.ZERO) == Vector3.ZERO, "no curve, no flow")
	river.curve = curve
	check(river.get_length() > 99.0, "curve back")
	# curve edit
	curve.set_point_position(2, Vector3(100.0, -6.0, 0.0))
	check(river.speed_at_offset(75.0) > river.speed_at_offset(25.0), "after an edit of the curve the lower half is steeper")
	# material
	var shader := Shader.new()
	shader.code = "shader_type spatial;\nuniform float flow_speed = 0.1;\nuniform float foam = 0.0;\nvoid fragment() { ALBEDO = vec3(flow_speed * 0.0 + foam * 0.0); }\n"
	var material := ShaderMaterial.new()
	material.shader = shader
	check(river.apply_to_material(material, 0.0, 50.0, 4.0, &"flow_speed", &"foam"), "uniform found")
	var set_speed := float(material.get_shader_parameter("flow_speed"))
	check(near(set_speed, river.mean_speed(0.0, 50.0) / 4.0, 1e-6), "texture speed set")
	var other := ShaderMaterial.new()
	other.shader = Shader.new()
	other.shader.code = "shader_type spatial;\nvoid fragment() { ALBEDO = vec3(1.0); }\n"
	check(not river.apply_to_material(other), "no uniform, nothing set")
	check(not river.apply_to_material(null), "null material")
	check(near(river.travel_time(), river.get_profile().travel_time(0.0, river.get_length()), 1e-6), "travel time of the whole river")
	holder.queue_free()
