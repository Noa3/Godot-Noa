extends SceneTree
## Checks of the Precipitation Kit without a window:
##   godot --headless --path misc/noa/packages/precipitation_kit -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	_state_model()
	_snow_line()
	_schedule()
	await _node()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL")
	quit(0 if failures == 0 else 1)


func _state_model() -> void:
	var s := PrecipitationState.new()
	# an hour of full rain soaks the ground
	for i in 3600:
		s.step(1.0, 1.0, 0.0, 10.0)
	check(is_equal_approx(s.wetness, 1.0), "full rain soaks the ground, got %f" % s.wetness)
	# it dries slowly: after 10 minutes still wet, after 2 hours dry
	for i in 600:
		s.step(1.0, 0.0, 0.0, 10.0)
	check(s.wetness > 0.2 and s.wetness < 0.9, "partly dry after 10 minutes, got %f" % s.wetness)
	for i in 7200:
		s.step(1.0, 0.0, 0.0, 10.0)
	check(s.wetness == 0.0, "dry after 2 hours")
	# snow settles in the cold and melts in the warm
	var c := PrecipitationState.new()
	for i in 600:
		c.step(1.0, 0.0, 1.0, -4.0)
	check(c.snow_cover > 0.9, "snow settles when cold, got %f" % c.snow_cover)
	var cover := c.snow_cover
	for i in 600:
		c.step(1.0, 0.0, 0.0, -4.0)
	check(is_equal_approx(c.snow_cover, cover), "snow stays below freezing")
	for i in 3600:
		c.step(1.0, 0.0, 0.0, 12.0)
	check(c.snow_cover == 0.0, "snow melts at 12 degrees within an hour")
	# warm snowfall does not settle
	var w := PrecipitationState.new()
	for i in 600:
		w.step(1.0, 0.0, 1.0, 8.0)
	check(w.snow_cover == 0.0, "no cover at 8 degrees")
	# rain melts faster than dry warmth
	var a := PrecipitationState.new()
	var b := PrecipitationState.new()
	a.snow_cover = 1.0
	b.snow_cover = 1.0
	for i in 300:
		a.step(1.0, 0.0, 0.0, 6.0)
		b.step(1.0, 1.0, 0.0, 6.0)
	check(b.snow_cover < a.snow_cover, "rain melts snow faster")


func _snow_line() -> void:
	check(is_equal_approx(SnowLine.for_day_of_year(196), 2600.0), "highest on the warmest day")
	check(absf(SnowLine.for_day_of_year(196 + 183) - 650.0) < 15.0, "lowest half a year later")
	var line_spring := SnowLine.for_day_of_year(100)
	check(line_spring > 650.0 and line_spring < 2600.0, "in between in spring")
	# from temperature: 10 degrees at the station = freezing level 1538 m above it
	check(absf(SnowLine.from_temperature(10.0, 0.0, 0.0) - 1538.46) < 1.0, "freezing level at 10 degrees")
	check(SnowLine.from_temperature(-20.0, 400.0, 300.0, 400.0) == 400.0, "never below the minimum")
	# amount
	check(SnowLine.amount(2500.0, 1500.0) > 0.99, "covered far above the line")
	check(SnowLine.amount(500.0, 1500.0) == 0.0, "bare far below the line")
	var on_line := SnowLine.amount(1500.0, 1500.0)
	check(on_line > 0.3 and on_line < 0.7, "half on the line, got %f" % on_line)
	check(SnowLine.amount(2000.0, 1500.0, 0.5, 70.0) < SnowLine.amount(2000.0, 1500.0, 0.5, 20.0), "steep rock keeps less")
	check(SnowLine.amount(1500.0, 1500.0, 1.0) > SnowLine.amount(1500.0, 1500.0, 0.0), "the shaded side keeps more")
	# applying to a material
	var shader := Shader.new()
	shader.code = "shader_type spatial;\nuniform float snow_line = 1000.0;\nvoid fragment() { ALBEDO = vec3(snow_line * 0.0001); }\n"
	var material := ShaderMaterial.new()
	material.shader = shader
	check(SnowLine.apply_to_material(material, 1750.0), "uniform found")
	check(is_equal_approx(float(material.get_shader_parameter("snow_line")), 1750.0), "uniform set")
	var other := ShaderMaterial.new()
	other.shader = Shader.new()
	other.shader.code = "shader_type spatial;\nvoid fragment() { ALBEDO = vec3(1.0); }\n"
	check(not SnowLine.apply_to_material(other, 1750.0), "no uniform, nothing set")
	check(not SnowLine.apply_to_material(null, 1.0), "null material")


func _schedule() -> void:
	var schedule := WeatherSchedule.new()
	# deterministic
	var a := schedule.sample(123456.0)
	var b := schedule.sample(123456.0)
	check(a.condition == b.condition and a.temperature_c == b.temperature_c and a.rain == b.rain, "same time, same weather")
	var other := WeatherSchedule.new()
	other.weather_seed = 99
	var differs := false
	for i in 50:
		if schedule.sample(i * 86400.0).temperature_c != other.sample(i * 86400.0).temperature_c:
			differs = true
	check(differs, "another seed gives other days")
	# a year of hours: all conditions occur, never rain and snow at once, snow only when cold
	var counts := {&"clear": 0, &"overcast": 0, &"rain": 0, &"snow": 0}
	var summer_temperature := 0.0
	var winter_temperature := 0.0
	var ok := true
	for hour in 365 * 24:
		var w := schedule.sample(hour * 3600.0)
		counts[w.condition] += 1
		if (w.rain > 0.0 and w.snow > 0.0) or w.rain < 0.0 or w.snow < 0.0 or w.rain > 1.0 or w.snow > 1.0:
			ok = false
		if w.snow > 0.0 and w.temperature_c > 0.5:
			ok = false
		if w.condition == &"rain" and w.temperature_c < 0.5:
			ok = false
		if w.snow_line_m < schedule.minimum_snow_line_m:
			ok = false
		# start_day 166, so hour/24 + 166 is the day of the year
		var doy := w.day_of_year
		if doy > 180 and doy < 215:
			summer_temperature += w.temperature_c
		elif doy > 345 or doy < 20:
			winter_temperature += w.temperature_c
	check(ok, "schedule values stay in their ranges")
	for key in counts:
		check(counts[key] > 100, "condition %s occurs in a year (%d hours)" % [key, counts[key]])
	check(counts[&"clear"] + counts[&"overcast"] > counts[&"rain"] + counts[&"snow"], "mostly dry")
	check(summer_temperature / (35.0 * 24.0) > winter_temperature / (40.0 * 24.0) + 8.0, "summer warmer than winter")
	# time before 0 is treated as 0
	check(schedule.sample(-5.0).day_of_year == schedule.sample(0.0).day_of_year, "negative time clamps")


func _node() -> void:
	var precipitation := Precipitation.new()
	root.add_child(precipitation)
	await process_frame   # the root is busy while the first frame is set up
	check(precipitation.get_child_count() == 2, "two particle systems, got %d" % precipitation.get_child_count())
	var rain_particles := precipitation.get_node("Rain") as GPUParticles3D
	var snow_particles := precipitation.get_node("Snow") as GPUParticles3D
	check(rain_particles != null and snow_particles != null, "Rain and Snow nodes")
	check(not rain_particles.emitting and not snow_particles.emitting, "nothing falls at intensity 0")
	precipitation.rain = 0.5
	check(rain_particles.emitting and not snow_particles.emitting, "rain only")
	check(is_equal_approx(rain_particles.amount_ratio, 0.5), "amount follows intensity")
	precipitation.set_weather(0.0, 1.0, 0.0)
	check(is_equal_approx(precipitation.rain, 0.0) and is_equal_approx(precipitation.snow, 1.0), "set_weather without easing")
	check(snow_particles.emitting and not rain_particles.emitting, "snow only")
	# easing over time
	precipitation.set_weather(1.0, 0.0, 10.0)
	precipitation._process(5.0)
	check(is_equal_approx(precipitation.rain, 0.5), "rain eased half way, got %f" % precipitation.rain)
	check(is_equal_approx(precipitation.snow, 0.5), "snow eased half way, got %f" % precipitation.snow)
	precipitation._process(10.0)
	check(is_equal_approx(precipitation.rain, 1.0) and precipitation.snow == 0.0, "eased to the target")
	# the particle count is bounded by the settings, not by the world
	check(rain_particles.amount == precipitation.max_rain_particles, "rain particle count")
	check(rain_particles.amount + snow_particles.amount <= 8000, "a few thousand particles in total")
	# volume follows the camera
	var camera := Camera3D.new()
	root.add_child(camera)
	await process_frame
	camera.global_position = Vector3(500.0, 30.0, -250.0)
	precipitation.camera = camera
	precipitation._process(0.016)
	check(absf(precipitation.global_position.x - 500.0) < 1.0 and absf(precipitation.global_position.z + 250.0) < 1.0, "volume follows the camera sideways")
	check(precipitation.global_position.y > 30.0 + precipitation.height - 1.0, "volume sits above the camera")
	# settings rebuild the volume
	precipitation.radius = 20.0
	await process_frame
	check(precipitation.get_child_count() == 2 and precipitation.get_node_or_null("Rain") != null, "two particle systems after a rebuild")
	# linking with other nodes through properties only
	var weather := Node.new()
	weather.set_script(_weather_stub())
	root.add_child(weather)
	precipitation.surface_weather = weather
	precipitation.temperature_c = -2.0
	precipitation.set_weather(0.0, 1.0, 0.0)
	for i in 40:
		precipitation._process(0.3)
	check(weather.get("snow") > 0.0, "SurfaceWeather.snow follows the cover, got %s" % str(weather.get("snow")))
	var clouds := Node.new()
	clouds.set_script(_cloud_stub())
	root.add_child(clouds)
	precipitation.cloud_layer = clouds
	precipitation._process(0.1)
	check(is_equal_approx(float(clouds.get("weather_boost")), 1.0), "CloudLayer.weather_boost follows the intensity")


func _weather_stub() -> GDScript:
	var script := GDScript.new()
	script.source_code = "extends Node\nvar wetness := 0.0\nvar snow := 0.0\n"
	script.reload()
	return script


func _cloud_stub() -> GDScript:
	var script := GDScript.new()
	script.source_code = "extends Node\nvar weather_boost := 0.0\n"
	script.reload()
	return script
