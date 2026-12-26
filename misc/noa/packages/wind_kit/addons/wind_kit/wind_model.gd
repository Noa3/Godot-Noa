class_name WindModel
extends RefCounted
## The wind model: turns one number, the storminess 0..1, plus a heading and a time into the
## values that every grass, tree, particle and water shader reads.
##
## Pure arithmetic, no scene access. Every game turns its own weather into [code]storminess[/code]
## (0.18 = fair-weather breeze, 0.5 = rainy front, 0.9 = storm) and a heading.
##
## World convention: -z is north, +x is east (Godot's usual one).

## Storminess of a calm, fair day; also the neutral point of [method strength_multiplier].
const FAIR_WEATHER := 0.18

## The shader uses 6.2832 for a full turn; the CPU twin uses the same number so both agree.
const SHADER_TAU := 6.2832


## Strength gain over the fair-weather breeze: 1 at 0.18, about 3.2 in a full storm.
static func strength_multiplier(storminess: float) -> float:
	return 1.0 + 2.2 * clampf((clampf(storminess, 0.0, 1.0) - FAIR_WEATHER) / 0.72, 0.0, 1.0)


## Slow gust envelope 0..1 from incommensurate sines: deterministic, never periodic within a play
## session and identical on every machine (no noise state).
static func gust_envelope(time: float, frequency: float) -> float:
	var t := time * frequency
	var v := 0.55 * sin(t) + 0.30 * sin(t * 2.31 + 1.3) + 0.15 * sin(t * 5.17 + 2.1)
	return 0.5 + 0.5 * v


## The wind at [param time] for a storminess and a heading (x, z; need not be normalised).
static func evaluate(settings: WindSettings, storminess: float, heading: Vector2, time: float) -> WindState:
	var storm := clampf(storminess, 0.0, 1.0)
	var envelope := gust_envelope(time, settings.gust_frequency)
	var state := WindState.new()
	state.strength = (settings.base_strength + settings.gust_strength * envelope) * strength_multiplier(storm)

	# A storm also veers: the slow heading wobble grows with storminess.
	var dir := Vector2(0.0, -1.0) if heading.length_squared() < 1e-6 else heading.normalized()
	var yaw := sin(time * 0.07) * (0.04 + 0.10 * storm)
	var c := cos(yaw)
	var s := sin(yaw)
	state.direction = Vector2(dir.x * c - dir.y * s, dir.x * s + dir.y * c)

	state.turbulence = settings.turbulence * (0.75 + 0.9 * storm)
	state.gust_wavelength = 55.0 - 25.0 * storm  # gust bands get shorter and harder in a storm
	state.gust_speed = 2.5 + 0.9 * state.strength  # bands travel downwind with the air
	state.gustiness = 0.35 + 0.5 * storm
	return state


## Heading (x, z) for a compass bearing the wind comes FROM, in a world where -z is north and +x is
## east. A wind from the north (0 degrees) moves south (+z).
static func heading_from_bearing(from_degrees: float) -> Vector2:
	var r := deg_to_rad(from_degrees)
	return Vector2(-sin(r), cos(r))


## Travelling gust bands at a world position, mean 1: the CPU twin of wind_gust_field() in
## wind_global.gdshaderinc. Lets audio, particles and gameplay follow the gusts that bend the grass.
static func gust_field(state: WindState, time: float, world_xz: Vector2) -> float:
	var d := state.direction
	if d.length_squared() < 1e-10:
		d = Vector2(1.0, 0.0)
	else:
		d = d.normalized()
	var wavelength := maxf(state.gust_wavelength, 1.0)
	var along := world_xz.dot(d) - time * state.gust_speed
	var across := world_xz.dot(Vector2(-d.y, d.x))
	var w := sin(along * SHADER_TAU / wavelength + sin(across * SHADER_TAU / (wavelength * 1.7)) * 1.3) \
			+ 0.5 * sin(along * SHADER_TAU / (wavelength * 0.43) + across * SHADER_TAU / (wavelength * 0.9) + 1.7)
	return maxf(0.0, 1.0 + state.gustiness * w * 0.6667)
