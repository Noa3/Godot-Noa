extends SceneTree
## Checks of the Astronomy Kit without a window:
##   godot --headless --path misc/noa/packages/astronomy_kit -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.
##
## The reference values are the worked examples of Jean Meeus, "Astronomical Algorithms" (2nd ed.): 7.a, 12.a, 25.a, 33.a,
## 47.a, and well known facts (solstice declination, equinox day length, the pole star).

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func near(a: float, b: float, tolerance: float) -> bool:
	return absf(a - b) <= tolerance


func _initialize() -> void:
	_time()
	_sun()
	_moon()
	_planets()
	_stars()
	await _node()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL")
	quit(0 if failures == 0 else 1)


func _time() -> void:
	check(AstroCalc.julian_day(1987, 1, 27) == 2446822.5, "julian day 1987-01-27")
	check(AstroCalc.julian_day(2000, 1, 1, 12) == 2451545.0, "julian day of J2000")
	check(AstroCalc.julian_day(333, 1, 27, 12, 0, 0.0, true) == 1842713.0, "julian day, Julian calendar")
	check(near(AstroCalc.julian_day_from_unix(0.0), 2440587.5, 1e-9), "unix epoch")
	var date := AstroCalc.calendar_date(2436116.31)
	check(date["year"] == 1957 and date["month"] == 10 and date["day"] == 4 and date["hour"] == 19 and date["minute"] == 26, "calendar date of Sputnik's day, got %s" % str(date))
	var roundtrip := AstroCalc.calendar_date(AstroCalc.julian_day(2026, 12, 31, 23, 59, 30.0))
	check(roundtrip["year"] == 2026 and roundtrip["month"] == 12 and roundtrip["day"] == 31 and roundtrip["minute"] == 59, "calendar round trip")
	check(near(AstroCalc.gmst(2446895.5), 197.693195, 1e-5), "GMST 1987-04-10 0h UT (Meeus 12.a)")
	check(near(AstroCalc.delta_t(AstroCalc.julian_day(2000, 1, 1)), 63.8, 0.5), "delta T in 2000")
	check(near(AstroCalc.mean_obliquity(0.0), 23.4392911, 1e-6), "obliquity of J2000")


func _sun() -> void:
	# Meeus 25.a: 1992 Oct 13, 0h TD
	var jd := 2448908.5 - AstroCalc.delta_t(2448908.5) / 86400.0
	var sun := AstroCalc.sun(AstroCalc.SkyFrame.new(jd, 47.0, 8.0))
	check(near(sun["ecliptic_lon_deg"], 199.90895, 0.002), "sun longitude, got %f" % sun["ecliptic_lon_deg"])
	check(near(sun["ra_deg"], 198.38083, 0.002), "sun right ascension, got %f" % sun["ra_deg"])
	check(near(sun["dec_deg"], -7.78507, 0.002), "sun declination, got %f" % sun["dec_deg"])
	check(near(sun["distance_au"], 0.99766, 0.00002), "sun distance")
	# solstice: declination 23.44 degrees, the sun at noon over the tropic
	var solstice := AstroCalc.sun(AstroCalc.SkyFrame.new(AstroCalc.julian_day(2026, 6, 21, 8, 24), 23.44, 0.0))
	check(near(solstice["dec_deg"], 23.44, 0.02), "solstice declination, got %f" % solstice["dec_deg"])
	# noon at the equator on the equinox: the sun is (almost) at the zenith
	var equinox := AstroCalc.sun(AstroCalc.SkyFrame.new(AstroCalc.julian_day(2026, 3, 20, 12, 0), 0.0, 0.0))
	check(equinox["alt_deg"] > 85.0, "sun near the zenith at the equator on the equinox, got %f" % equinox["alt_deg"])
	# a day of 12 hours at the equator, sunrise near 6 and sunset near 18 (local mean time of longitude 0)
	var midnight := AstroCalc.julian_day(2026, 3, 20) 
	var rise := AstroCalc.sun_crossing_hours(midnight, 0.0, 0.0, AstroCalc.ALT_SUNRISE_DEG, true)
	var set_h := AstroCalc.sun_crossing_hours(midnight, 0.0, 0.0, AstroCalc.ALT_SUNRISE_DEG, false)
	check(near(rise, 6.0, 0.2) and near(set_h, 18.1, 0.2), "equator equinox sunrise %.2f sunset %.2f" % [rise, set_h])
	# polar night and midnight sun give NAN
	check(is_nan(AstroCalc.sun_crossing_hours(AstroCalc.julian_day(2026, 12, 21), 80.0, 0.0, AstroCalc.ALT_SUNRISE_DEG, true)), "no sunrise in the polar night")
	check(is_nan(AstroCalc.sun_crossing_hours(AstroCalc.julian_day(2026, 6, 21), 80.0, 0.0, AstroCalc.ALT_SUNRISE_DEG, false)), "no sunset in the midnight sun")
	# midsummer at 47 N is a long day, midwinter a short one
	var long_day := AstroCalc.sun_crossing_hours(AstroCalc.julian_day(2026, 6, 21), 47.0, 0.0, AstroCalc.ALT_SUNRISE_DEG, false) - AstroCalc.sun_crossing_hours(AstroCalc.julian_day(2026, 6, 21), 47.0, 0.0, AstroCalc.ALT_SUNRISE_DEG, true)
	var short_day := AstroCalc.sun_crossing_hours(AstroCalc.julian_day(2026, 12, 21), 47.0, 0.0, AstroCalc.ALT_SUNRISE_DEG, false) - AstroCalc.sun_crossing_hours(AstroCalc.julian_day(2026, 12, 21), 47.0, 0.0, AstroCalc.ALT_SUNRISE_DEG, true)
	check(near(long_day, 15.8, 0.3) and near(short_day, 8.5, 0.3), "day lengths at 47 N: %.2f h and %.2f h" % [long_day, short_day])
	# equation of time: about -14.2 minutes in mid February, +16.4 in early November
	check(near(AstroCalc.equation_of_time_minutes(AstroCalc.julian_day(2026, 2, 11, 12)), -14.2, 0.4), "equation of time in February")
	check(near(AstroCalc.equation_of_time_minutes(AstroCalc.julian_day(2026, 11, 3, 12)), 16.4, 0.4), "equation of time in November")
	check(AstroCalc.refraction_deg(0.0) > 0.4 and AstroCalc.refraction_deg(0.0) < 0.7 and AstroCalc.refraction_deg(60.0) < 0.02 and AstroCalc.refraction_deg(-5.0) == 0.0, "refraction")


func _moon() -> void:
	# Meeus 47.a: 1992 April 12, 0h TD
	var ecliptic := AstroCalc.moon_ecliptic((2448724.5 - AstroCalc.J2000) / 36525.0)
	check(near(ecliptic.x, 133.162655, 0.002), "moon longitude, got %f" % ecliptic.x)
	check(near(ecliptic.y, -3.229126, 0.002), "moon latitude, got %f" % ecliptic.y)
	check(near(ecliptic.z, 368409.7, 5.0), "moon distance, got %f" % ecliptic.z)
	# phases: new moon 2024-01-11 11:57 UT, full moon 2024-01-25 17:54 UT, first quarter 2024-01-18 03:53 UT
	var new_moon := AstroCalc.moon(AstroCalc.SkyFrame.new(AstroCalc.julian_day(2024, 1, 11, 11, 57), 0.0, 0.0))
	check(new_moon["illuminated_fraction"] < 0.01, "new moon is dark, got %f" % new_moon["illuminated_fraction"])
	var full_moon := AstroCalc.moon(AstroCalc.SkyFrame.new(AstroCalc.julian_day(2024, 1, 25, 17, 54), 0.0, 0.0))
	check(full_moon["illuminated_fraction"] > 0.99, "full moon is bright, got %f" % full_moon["illuminated_fraction"])
	var quarter := AstroCalc.moon(AstroCalc.SkyFrame.new(AstroCalc.julian_day(2024, 1, 18, 3, 53), 0.0, 0.0))
	check(near(quarter["illuminated_fraction"], 0.5, 0.03) and quarter["waxing"], "first quarter is half and waxing, got %f" % quarter["illuminated_fraction"])
	var last_quarter := AstroCalc.moon(AstroCalc.SkyFrame.new(AstroCalc.julian_day(2024, 2, 2, 23, 18), 0.0, 0.0))
	check(near(last_quarter["illuminated_fraction"], 0.5, 0.03) and not last_quarter["waxing"], "last quarter is half and waning")
	check(near(new_moon["angular_diameter_deg"], 0.53, 0.04), "moon is half a degree wide")


func _planets() -> void:
	# Meeus 33.a: Venus, 1992 Dec 20, 0h TD: RA 316.1727, Dec -18.8880, distance 0.910845 au
	var jd := 2448976.5 - AstroCalc.delta_t(2448976.5) / 86400.0
	var venus := AstroCalc.planet(AstroCalc.Planet.VENUS, AstroCalc.SkyFrame.new(jd, 0.0, 0.0))
	check(near(venus["ra_deg"], 316.1727, 0.05), "venus right ascension, got %f" % venus["ra_deg"])
	check(near(venus["dec_deg"], -18.888, 0.05), "venus declination, got %f" % venus["dec_deg"])
	check(near(venus["distance_au"], 0.910845, 0.002), "venus distance")
	check(venus["magnitude"] < -3.5 and venus["magnitude"] > -4.9, "venus is bright, got %f" % venus["magnitude"])
	# Jupiter in 2026 is bright, Saturn fainter than Jupiter, all five give sane numbers
	var frame := AstroCalc.SkyFrame.new(AstroCalc.julian_day(2026, 6, 1), 47.0, 8.0)
	var jupiter := AstroCalc.planet(AstroCalc.Planet.JUPITER, frame)
	var saturn := AstroCalc.planet(AstroCalc.Planet.SATURN, frame)
	check(jupiter["magnitude"] < -1.4 and jupiter["magnitude"] > -3.2, "jupiter magnitude %f" % jupiter["magnitude"])
	check(saturn["magnitude"] > jupiter["magnitude"] and saturn["magnitude"] < 2.0, "saturn magnitude %f" % saturn["magnitude"])
	for body in 5:
		var planet := AstroCalc.planet(body, frame)
		check(planet["distance_au"] > 0.3 and planet["distance_au"] < 11.0 and planet["alt_deg"] >= -90.0 and planet["alt_deg"] <= 90.0, "planet %d is somewhere sane" % body)


func _stars() -> void:
	# the pole star stands at the height of the latitude, in the north
	var frame := AstroCalc.SkyFrame.new(AstroCalc.julian_day(2026, 1, 15, 21), 47.0, 8.0)
	var polaris := frame.star_to_horizontal(37.9546, 89.2641)
	check(near(polaris.x, 47.0, 1.5), "Polaris height %.2f" % polaris.x)
	check(polaris.y < 2.0 or polaris.y > 358.0, "Polaris in the north, got %.2f" % polaris.y)
	# Sirius culminates in the south at a height of 90 - lat - 16.7
	var best := -90.0
	for minute in range(0, 24 * 60, 5):
		var f := AstroCalc.SkyFrame.new(AstroCalc.julian_day(2026, 1, 15, 0) + minute / 1440.0, 47.0, 8.0)
		best = maxf(best, f.star_to_horizontal(101.2871, -16.7161).x)
	check(near(best, 90.0 - 47.0 - 16.7, 0.4), "Sirius culmination %.2f" % best)
	# star map: direction and pixel round trip, brightness
	var direction := StarMap.direction_of(101.2871, -16.7161)
	check(near(direction.length(), 1.0, 1e-6), "unit direction")
	check(near(StarMap.direction_of(0.0, 0.0).x, 1.0, 1e-9) and near(StarMap.direction_of(0.0, 90.0).y, 1.0, 1e-9), "equinox on +x, pole on +y")
	var pixel := StarMap.pixel_of(Vector3(0.0, 0.0, -1.0), 4096, 2048)
	check(near(pixel.y, 1024.0, 0.5), "horizon row")
	check(StarMap.brightness_of(-1.5) == 1.0 and StarMap.brightness_of(6.5) > 0.1 and StarMap.brightness_of(6.5) < 0.25, "star brightness")
	var rows := StarMap.load_catalogue()
	check(rows.size() > 8000, "catalogue size %d" % rows.size())
	var image := StarMap.bake(1024, 6.5)
	check(image.get_width() == 1024 and image.get_height() == 512, "baked size")
	# Sirius is painted where the mapping says
	var at := StarMap.pixel_of(StarMap.direction_of(101.2871, -16.7161), 1024, 512)
	var colour := image.get_pixel(int(at.x), int(at.y))
	check(colour.r + colour.g + colour.b > 1.5, "Sirius is painted, got %s" % str(colour))
	var dark := image.get_pixel(int(at.x) - 40, int(at.y) + 40)
	check(dark.r + dark.g + dark.b < 1.2, "and its surroundings are mostly dark")
	var dim_count := 0
	for y in range(0, 512, 8):
		for x in range(0, 1024, 8):
			if image.get_pixel(x, y).r > 0.0:
				dim_count += 1
	check(dim_count > 50, "stars are spread over the sky (%d)" % dim_count)


func _node() -> void:
	var root_node := Node3D.new()
	root.add_child(root_node)
	var sun_light := DirectionalLight3D.new()
	sun_light.name = "Sun"
	root_node.add_child(sun_light)
	var moon_light := DirectionalLight3D.new()
	moon_light.name = "Moon"
	root_node.add_child(moon_light)
	var sky := SkyAstronomy.new()
	sky.sun_light = sun_light
	sky.moon_light = moon_light
	sky.show_stars = false   # no window here: the star picture is checked in the render check
	sky.refraction = false
	sky.latitude_deg = 47.0
	sky.longitude_deg = 8.0
	root_node.add_child(sky)
	await process_frame
	# noon on midsummer: the sun high in the south, the light shines downwards
	sky.set_utc(2026, 6, 21, 0, 0)
	sky.set_local_solar_time(12.0)
	check(near(sky.get_local_solar_time(), 12.0, 1e-6), "local solar time round trip")
	sky.refresh()
	var to_sun := sky.get_sun_direction()
	check(to_sun.y > 0.9, "midsummer noon sun is high (%f)" % to_sun.y)
	check(near(sky.get_sun_altitude(), 90.0 - 47.0 + 23.4, 0.8), "sun height at noon %.2f" % sky.get_sun_altitude())
	check((sun_light.global_basis.z - to_sun).length() < 1e-4, "the sun light's +Z points at the sun")
	check(sun_light.light_energy > 0.99 * sky.sun_energy, "full sun energy at noon")
	var south := sky.compass_to_world(180.0)
	check(near(south.z, 1.0, 1e-6), "south is +Z when the world is not turned")
	check(to_sun.dot(south) > 0.2, "the noon sun is on the south side")
	# midnight: sun below the horizon, no sun energy
	sky.set_local_solar_time(0.0)
	sky.refresh()
	check(sky.get_sun_altitude() < -15.0 and sun_light.light_energy == 0.0, "no sun at midnight")
	# a turned world: north is -Z turned by the offset
	sky.north_offset_deg = 90.0
	var north := sky.compass_to_world(0.0)
	check((north - Vector3(-1.0, 0.0, 0.0)).length() < 1e-6, "north with offset 90 is -X, got %s" % str(north))
	sky.north_offset_deg = 0.0
	# moonlight only at night, with the moon up, and weaker with the phase
	sky.set_utc(2024, 1, 25, 17, 54)   # full moon
	var full_night := -1.0
	for hour in 24:
		sky.julian_day = AstroCalc.julian_day(2024, 1, 25, 0, 0) + hour / 24.0
		sky.refresh()
		if sky.moon_state["alt_deg"] > 20.0 and sky.sun_state["alt_deg"] < -15.0:
			full_night = moon_light.light_energy
			check((moon_light.global_basis.z - sky.get_moon_direction()).length() < 1e-4, "the moon light's +Z points at the moon")
			break
	check(full_night > 0.5 * sky.moon_energy, "full moon lights the night (%f)" % full_night)
	sky.set_utc(2024, 1, 25, 12, 0)
	sky.refresh()
	check(moon_light.light_energy < 0.01 or sky.moon_state["alt_deg"] < 0.0, "no moonlight at noon")
	# time runs
	sky.set_utc(2026, 6, 21, 0, 0)
	sky.time_scale = 3600.0
	var before := sky.julian_day
	sky._process(1.0)
	check(near(sky.julian_day - before, 1.0 / 24.0, 1e-9), "an hour per second")
	sky.time_scale = 0.0
	check(sky.get_utc()["year"] == 2026, "utc dictionary")
	root_node.queue_free()
