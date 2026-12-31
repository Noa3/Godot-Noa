class_name PrecipitationState
extends RefCounted
## What the weather has left on the ground: how wet it is and how much snow lies. Rain wets the ground and fills puddles,
## the ground dries slowly when it stops; snow settles when it is cold and melts when it is warm (faster in rain). The
## numbers are the [code]wetness[/code] and [code]snow[/code] of SurfaceWeather, 0 to 1.
##
## A pure model: [method step] with the seconds that passed, the rain and snow intensity (0 to 1) and the temperature.

## Seconds of full rain until the ground is soaked (wetness 1).
var soak_seconds := 150.0
## Seconds without rain until soaked ground is dry again.
var dry_seconds := 900.0
## Seconds of full snowfall until the snow cover is complete (1.0).
var cover_seconds := 400.0
## Melting: seconds for a complete cover to melt at 10 degrees above freezing.
var melt_seconds_at_10c := 900.0
## Below this temperature snow stays on the ground (and snowfall settles); above it snow melts.
var freezing_c := 0.5

var wetness := 0.0
var snow_cover := 0.0


func step(delta: float, rain: float, snow: float, temperature_c: float) -> void:
	# rain wets, then the ground dries
	if rain > 0.0:
		wetness = minf(1.0, wetness + rain * delta / soak_seconds)
	else:
		wetness = maxf(0.0, wetness - delta / dry_seconds)
	# snow settles when it is cold and melts when it is warm; rain melts it a little more
	if snow > 0.0 and temperature_c <= freezing_c + 1.5:
		snow_cover = minf(1.0, snow_cover + snow * delta / cover_seconds)
	if temperature_c > freezing_c and snow_cover > 0.0:
		var warmth := (temperature_c - freezing_c) / 10.0
		var melt := warmth * delta / melt_seconds_at_10c * (1.0 + 2.0 * rain)
		snow_cover = maxf(0.0, snow_cover - melt)
		# melt water wets the ground
		wetness = minf(1.0, wetness + melt * 0.5)
	# a snow cover on the ground is not "wet" in the puddle sense
	if snow_cover > 0.6:
		wetness = minf(wetness, 1.0 - snow_cover)
