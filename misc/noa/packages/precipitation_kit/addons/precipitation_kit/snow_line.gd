class_name SnowLine
extends RefCounted
## Where snow lies on the mountains. Two simple models and the way snow spreads around the line:
##  - [method for_day_of_year]: a season curve between a summer and a winter height (the defaults suit the Alps),
##  - [method from_temperature]: from the temperature at a place: the freezing level (where it is 0 degrees, falling
##    6.5 degrees per kilometre) minus a margin, because snow reaches below the freezing level.
## [method amount] says how much of the ground at a height is snow-covered, with slope and aspect.
## [method apply_to_material] hands the height to the shader of Terrain Layers (parameter snow_line) or to any shader
## with a uniform of that name.

const LAPSE_RATE := 0.0065   # degrees Celsius per metre


## Snow line in metres on the given day (1 to 366). Highest on [param warmest_day], lowest half a year later.
static func for_day_of_year(day_of_year: int, summer_m := 2600.0, winter_m := 650.0, warmest_day := 196) -> float:
	var phase := TAU * (float(day_of_year) - float(warmest_day)) / 365.25
	var winter := (1.0 - cos(phase)) * 0.5     # 0 at the warmest day, 1 half a year later
	return summer_m - winter * (summer_m - winter_m)


## Snow line from the air temperature [param temperature_c] measured at [param station_altitude_m].
## [param margin_m]: snow falls this far below the freezing level. Never below [param minimum_m].
static func from_temperature(temperature_c: float, station_altitude_m := 0.0, margin_m := 300.0, minimum_m := 0.0) -> float:
	var freezing_level := station_altitude_m + temperature_c / LAPSE_RATE
	return maxf(freezing_level - margin_m, minimum_m)


## How much of the ground is snow-covered, 0 to 1, at [param height] metres.
## [param northness] 0 = sun-facing slope, 0.5 = flat or sideways, 1 = shaded slope (snow lasts longer there).
## [param slope_deg]: steep rock above about 55 degrees keeps no cover. The line is blurred by +-[param band_m].
static func amount(height: float, line: float, northness := 0.5, slope_deg := 0.0, band_m := 100.0) -> float:
	var bias := clampf((height - line) / band_m, -1.0, 1.0)
	var t := clampf(0.5 + bias * 0.55, 0.0, 1.0)
	t *= 1.0 - clampf((slope_deg - 55.0) / 20.0, 0.0, 0.75)
	t *= 0.75 + 0.5 * clampf(northness, 0.0, 1.0)
	return clampf(t, 0.0, 1.0)


## Sets the uniform [code]snow_line[/code] of the material's shader if it has one. Returns true if it did.
static func apply_to_material(material: ShaderMaterial, line: float) -> bool:
	if material == null or material.shader == null:
		return false
	for uniform in material.shader.get_shader_uniform_list():
		if uniform["name"] == "snow_line":
			material.set_shader_parameter("snow_line", line)
			return true
	return false
