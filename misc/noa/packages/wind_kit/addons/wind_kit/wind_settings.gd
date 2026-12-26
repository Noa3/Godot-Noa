@tool
class_name WindSettings
extends Resource
## Tuning of one world's wind. Units are a "wind feel", roughly m/s: 1.4 is a light breeze.

## Strength of the steady part of the wind in fair weather.
@export_range(0.0, 8.0, 0.05) var base_strength := 1.4
## Extra strength that the gusts add on top of the steady part.
@export_range(0.0, 8.0, 0.05) var gust_strength := 2.4
## How fast the gust envelope changes (radians per second of wind time).
@export_range(0.01, 2.0, 0.01) var gust_frequency := 0.22
## Cross-wind wobble of the vegetation (0 = none).
@export_range(0.0, 2.0, 0.05) var turbulence := 0.6
