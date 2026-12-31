class_name WeatherSchedule
extends Resource
## A weather that is a pure function of the time: the same time and seed always give the same weather, so saving, loading
## and skipping time reproduce it exactly, and nothing needs to be stored. Seasons set the temperature and the chance of
## rain, a hash of the day and the hour adds fronts that pass. [method sample] returns what to show:
##
## [codeblock]
## var schedule := WeatherSchedule.new()
## var w := schedule.sample(game_seconds)
## precipitation.set_weather(w.rain, w.snow, 30.0)       # Precipitation node
## precipitation.temperature_c = w.temperature_c
## SnowLine.apply_to_material(terrain_material, w.snow_line_m)
## [/codeblock]
##
## The numbers are invented to be plausible (a temperate climate), not measured; change them to your own world.

## Seed of the weather; another seed gives other days.
@export var weather_seed := 1
## Seconds of game time per day (86400 = real time).
@export var seconds_per_day := 86400.0
## Day of the year (1 to 366) at time 0.
@export_range(1, 366) var start_day := 166
## Mean temperature of the warmest and the coldest time of the year at the place, degrees Celsius.
@export var summer_temperature_c := 17.0
@export var winter_temperature_c := -1.0
## Day of the year of the warmest day.
@export_range(1, 366) var warmest_day := 196
## Altitude of the place in metres; sets the snow line through the freezing level.
@export var site_altitude_m := 450.0
## 0 = dry climate, 1 = very wet: shifts the share of rainy days.
@export_range(0.0, 1.0, 0.01) var wetness_bias := 0.5
## Never a snow line below this height, metres.
@export var minimum_snow_line_m := 400.0


class WeatherSample:
	extends RefCounted
	## "clear", "overcast", "rain" or "snow"
	var condition := &"clear"
	var temperature_c := 10.0
	## Intensity of rain and snow, 0 to 1 (zero unless it falls).
	var rain := 0.0
	var snow := 0.0
	## Cloudiness 0 to 1, for CloudLayer coverage.
	var cloud_cover := 0.2
	## Height where snow lies on the ground, metres.
	var snow_line_m := 2500.0
	var day_of_year := 1


func sample(time_seconds: float) -> WeatherSample:
	var t := maxf(time_seconds, 0.0)
	var day_index := int(floor(t / seconds_per_day))
	var hour := fposmod(t, seconds_per_day) / seconds_per_day * 24.0
	var doy := ((start_day - 1 + day_index) % 365) + 1
	# seasons: +1 on the warmest day, -1 half a year later
	var season := cos(TAU * (float(doy) - float(warmest_day)) / 365.25)
	var mean := (summer_temperature_c + winter_temperature_c) * 0.5
	var amplitude := (summer_temperature_c - winter_temperature_c) * 0.5
	var day_anomaly := (_hash01(day_index, weather_seed) - 0.5) * 6.0
	# a little warmer in the afternoon
	var daily := cos(TAU * (hour - 15.0) / 24.0) * 2.0
	var temperature := mean + amplitude * season + day_anomaly + daily
	# precipitation tendency: wetter in summer, a daily value, and an hourly front
	var tendency := wetness_bias - season * 0.15 + (_hash01(day_index, weather_seed ^ 0x9E3779B9) - 0.5) * 1.0
	var hourly := (_hash01(day_index * 24 + int(hour), weather_seed ^ 0x85EBCA6B) - 0.5) * 0.4
	var wet := clampf(tendency + hourly, 0.0, 1.0)
	var sample := WeatherSample.new()
	sample.day_of_year = doy
	sample.temperature_c = temperature
	sample.cloud_cover = clampf(0.15 + wet * 0.9, 0.0, 1.0)
	if wet > 0.66:
		var strength := clampf((wet - 0.66) / 0.34, 0.0, 1.0)
		var intensity := lerpf(0.2, 1.0, strength)
		if temperature < 0.5:
			sample.condition = &"snow"
			sample.snow = intensity
		else:
			sample.condition = &"rain"
			sample.rain = intensity
	elif wet > 0.46:
		sample.condition = &"overcast"
	sample.snow_line_m = SnowLine.from_temperature(temperature, site_altitude_m, 300.0, minimum_snow_line_m)
	return sample


## Integer mix to [0, 1). No random source, so the same inputs always give the same number.
static func _hash01(a: int, b: int) -> float:
	var h := (a * 374761393 + b * 668265263) & 0xFFFFFFFF
	h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
	h = h ^ (h >> 16)
	return float(h & 0xFFFFFF) / float(0x1000000)
