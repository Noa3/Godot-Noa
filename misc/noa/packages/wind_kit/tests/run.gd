extends SceneTree
## Checks of the Wind Kit without a window:
##   godot --headless --path misc/noa/packages/wind_kit -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.
##
## The reference numbers come from a direct transcription of the original C# wind model of the
## project the kit was taken from, evaluated in double precision (see README, "Origin").

# storminess, bearing from, time, then: direction x, direction z, strength, turbulence,
# gust wavelength, gust speed, gustiness, gust field at (12.5, -7.25).
const REFERENCE := [
	[0.18, 270.0, 0.0, 1.000000, -0.000000, 3.102259, 0.547200, 50.500000, 5.292033, 0.440000, 1.094085],
	[0.0, 270.0, 10.0, 0.999668, 0.025766, 3.310971, 0.450000, 55.000000, 5.479874, 0.350000, 1.271989],
	[0.5, 45.0, 123.4, -0.750703, 0.660640, 6.664498, 0.720000, 42.500000, 8.498048, 0.600000, 0.905973],
	[0.9, 180.0, 600.0, -0.118866, -0.992910, 7.099178, 0.936000, 32.500000, 8.889260, 0.800000, 1.557424],
	[1.0, 0.0, 3600.5, -0.090875, 0.995862, 10.082634, 0.990000, 30.000000, 11.574370, 0.850000, 1.095198],
]

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func near(a: float, b: float, tolerance: float = 2e-4) -> bool:
	return absf(a - b) <= tolerance


func _initialize() -> void:
	await process_frame  # let the root finish its setup, so that _ready runs for added nodes
	test_model_against_reference()
	test_bearing()
	test_globals()
	test_system()
	test_bindings()
	test_project_settings()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func test_model_against_reference() -> void:
	var settings := WindSettings.new()
	for row in REFERENCE:
		var state := WindModel.evaluate(settings, row[0], WindModel.heading_from_bearing(row[1]), row[2])
		var label := "storm %s bearing %s time %s" % [row[0], row[1], row[2]]
		check(near(state.direction.x, row[3]), "direction x, " + label)
		check(near(state.direction.y, row[4]), "direction z, " + label)
		check(near(state.strength, row[5]), "strength, " + label)
		check(near(state.turbulence, row[6]), "turbulence, " + label)
		check(near(state.gust_wavelength, row[7]), "gust wavelength, " + label)
		check(near(state.gust_speed, row[8]), "gust speed, " + label)
		check(near(state.gustiness, row[9]), "gustiness, " + label)
		check(near(WindModel.gust_field(state, row[2], Vector2(12.5, -7.25)), row[10]), "gust field, " + label)
	# The multiplier is 1 in fair weather and about 3.2 in a full storm.
	check(near(WindModel.strength_multiplier(0.18), 1.0), "multiplier in fair weather")
	check(near(WindModel.strength_multiplier(0.9), 3.2), "multiplier in a storm")
	# A zero heading must not give NaN.
	var calm := WindModel.evaluate(settings, 0.2, Vector2.ZERO, 5.0)
	check(is_finite(calm.direction.x) and is_finite(calm.direction.y), "zero heading stays finite")
	check(near(calm.direction.length(), 1.0), "direction has unit length")


func test_bearing() -> void:
	# A wind from the west (270) moves east (+x); from the north (0) it moves south (+z).
	var west := WindModel.heading_from_bearing(270.0)
	check(near(west.x, 1.0) and near(west.y, 0.0), "wind from the west moves east")
	var north := WindModel.heading_from_bearing(0.0)
	check(near(north.x, 0.0) and near(north.y, 1.0), "wind from the north moves south")
	var state := WindState.new()
	state.direction = west
	check(near(state.bearing_to_degrees(), 90.0), "bearing towards of an east wind is 90")
	state.direction = north
	check(near(state.bearing_to_degrees(), 180.0), "bearing towards of a south wind is 180")


func test_globals() -> void:
	WindGlobals.declare()
	WindGlobals.declare()  # twice: must not raise an error
	# The test project declares the parameters in its project settings, like the plugin does.
	for p in WindGlobals.PARAMETERS:
		check(ProjectSettings.has_setting("shader_globals/" + String(p[0])), "declared in the project settings: " + String(p[0]))
	check(not WindGlobals.declare_in_project_settings(), "declaring again changes nothing")
	var state := WindModel.evaluate(WindSettings.new(), 0.5, Vector2(1.0, 0.0), 30.0)
	WindGlobals.publish(state, 30.0)
	# The headless renderer keeps no values, so the read-back only runs with a real renderer.
	if RenderingServer.global_shader_parameter_get(WindGlobals.STRENGTH) == null:
		print("note: no renderer here, shader parameter read-back skipped")
	else:
		var direction: Vector3 = RenderingServer.global_shader_parameter_get(WindGlobals.DIRECTION)
		check(near(direction.x, state.direction.x) and near(direction.z, state.direction.y), "direction published")
		check(near(RenderingServer.global_shader_parameter_get(WindGlobals.STRENGTH), state.strength), "strength published")
		check(near(RenderingServer.global_shader_parameter_get(WindGlobals.TIME), 30.0), "time published")
	check(near(WindGlobals.gust_field(Vector2(3.0, 4.0)), WindModel.gust_field(state, 30.0, Vector2(3.0, 4.0))), "CPU gust field")
	var flow := WindGlobals.flow_at(Vector2(3.0, 4.0))
	check(flow.length() > 0.0 and near(flow.normalized().dot(state.direction), 1.0), "flow follows the direction")


func test_system() -> void:
	var system := WindSystem.new()
	system.storminess = 0.18
	system.bearing_from = 270.0
	system.ease_seconds = 10.0
	root.add_child(system)  # runs _ready
	check(system.state != null, "state after ready")
	check(near(system._storm_now, 0.18), "starts at the set storminess")
	system.storminess = 0.9
	for i in 600:  # 10 s at 60 fps: about 95 percent of the way
		system._update(1.0 / 60.0)
	check(system._storm_now > 0.82 and system._storm_now < 0.9, "eases towards the new storminess (%f)" % system._storm_now)
	system.snap()
	check(near(system._storm_now, 0.9), "snap jumps to the set value")
	# Bearing takes the short way round: 350 -> 10 turns by 20 degrees, not by 340.
	system.bearing_from = 350.0
	system.snap()
	system.bearing_from = 10.0
	system._update(1.0 / 60.0)
	check(system._bearing_now > 349.0 or system._bearing_now < 11.0, "bearing turns the short way (%f)" % system._bearing_now)
	var seen := [0]
	system.wind_changed.connect(func(_s: WindState) -> void: seen[0] += 1)
	system._update(0.1)
	check(seen[0] == 1, "wind_changed emitted")
	var t0 := system.wind_time
	system.time_scale = 0.0
	system._update(1.0)
	check(near(system.wind_time, t0), "time_scale 0 freezes the wind clock")
	system.queue_free()


class Dummy:
	extends Node
	var wind_speed := 0.0
	var wind_direction := Vector2.ZERO
	var wave_direction := 0.0


func test_bindings() -> void:
	var system := WindSystem.new()
	system.ease_seconds = 0.0
	system.storminess = 0.5
	system.bearing_from = 270.0
	var dummy := Dummy.new()
	dummy.name = "Dummy"
	system.add_child(dummy)
	var speed := WindBinding.new()
	speed.target = NodePath("Dummy")
	speed.property = &"wind_speed"
	speed.source = WindBinding.Source.STRENGTH
	speed.scale = 2.0
	speed.offset = 1.0
	var direction := WindBinding.new()
	direction.target = NodePath("Dummy")
	direction.property = &"wind_direction"
	direction.source = WindBinding.Source.DIRECTION_VECTOR2
	var degrees := WindBinding.new()
	degrees.target = NodePath("Dummy")
	degrees.property = &"wave_direction"
	degrees.source = WindBinding.Source.BEARING_TO_DEGREES
	var missing := WindBinding.new()  # a property that does not exist must be ignored
	missing.target = NodePath("Dummy")
	missing.property = &"no_such_property"
	system.bindings = [speed, direction, degrees, missing]
	root.add_child(system)
	var state := system.state
	check(near(dummy.wind_speed, state.strength * 2.0 + 1.0), "binding: strength * scale + offset")
	check(dummy.wind_direction.is_equal_approx(state.direction), "binding: direction vector")
	check(near(dummy.wave_direction, state.bearing_to_degrees()), "binding: bearing in degrees")
	system.queue_free()


func test_project_settings() -> void:
	# Only checks the shape of what the plugin would write; the test project is left unchanged.
	for p in WindGlobals.PARAMETERS:
		check(typeof(p[0]) == TYPE_STRING_NAME and typeof(p[2]) == TYPE_STRING, "parameter table row: " + String(p[0]))
