class_name WaterFlow
extends RefCounted
## How fast water runs, from the fall of its surface, the roughness of the bed and the amount of water. Pure functions.
##
## The model is the one of Manning for a wide open channel. With the discharge per metre of width [code]q[/code] (m2/s), the
## fall of the surface [code]S[/code] (metres per metre) and the roughness [code]n[/code]:
## [codeblock]
## depth = (q * n / sqrt(S)) ^ 0.6
## speed = q / depth = (sqrt(S) / n) ^ 0.6 * q ^ 0.4
## [/codeblock]
## The same water runs thin and fast where it is steep, and slow and deep where it is level. It never stands: speed is held
## between a lower limit (the water cannot get deeper than [param max_depth]) and an upper one.

## Manning roughness of some beds (s / m^(1/3)).
const SMOOTH_CONCRETE := 0.013
const CANAL := 0.030
const CLEAN_STREAM := 0.035
const BROOK := 0.045
const WEEDY_STREAM := 0.075
const ROCKY_TORRENT := 0.10

const GRAVITY := 9.81


## Speed in metres per second.
## [param slope]: fall of the surface, metres per metre (0.01 = one metre per hundred). Zero or negative: level water.
## [param discharge_per_metre]: m2/s, the water that passes each metre of width every second (a brook carries about 0.1 to 0.3).
## [param max_depth]: deepest the water gets before it is a pond; with it the slowest speed is [code]q / max_depth[/code].
## [param max_speed]: upper limit of the model (a torrent over rocks hardly passes 4 to 5 m/s).
static func speed(slope: float, roughness: float, discharge_per_metre: float, max_depth := 0.6, max_speed := 4.0) -> float:
	var free := 0.0
	if slope > 0.0 and roughness > 0.0 and discharge_per_metre > 0.0:
		free = pow(sqrt(slope) / roughness, 0.6) * pow(discharge_per_metre, 0.4)
	var slowest := discharge_per_metre / maxf(max_depth, 0.001)
	return clampf(free, minf(slowest, max_speed), max_speed)


## Depth in metres of the water that runs at [param speed_m_s] with [param discharge_per_metre] (continuity: depth = q / v).
static func depth(speed_m_s: float, discharge_per_metre: float) -> float:
	return discharge_per_metre / maxf(speed_m_s, 0.001)


## Froude number: below 1 the flow is calm (tranquil), above 1 it shoots and breaks into white water.
static func froude(speed_m_s: float, depth_m: float) -> float:
	return speed_m_s / sqrt(GRAVITY * maxf(depth_m, 0.001))


## How much white water to show, 0 to 1: nothing for calm water (Froude below 0.5), full for a torrent (above 1.2).
static func foam_amount(froude_number: float) -> float:
	return smoothstep(0.5, 1.2, froude_number)


## Slope (metres per metre) that makes water of [param discharge_per_metre] run at [param speed_m_s]: the inverse of [method speed].
static func slope_for_speed(speed_m_s: float, roughness: float, discharge_per_metre: float) -> float:
	if speed_m_s <= 0.0 or discharge_per_metre <= 0.0:
		return 0.0
	var root := roughness * pow(speed_m_s / pow(discharge_per_metre, 0.4), 1.0 / 0.6)
	return root * root


## Converts a speed to the [code]flow_speed[/code] of a scrolling water shader: texture repeats per second along the water,
## when one repeat of the texture is [param repeat_length_m] metres long on the water (the length of the mesh divided by
## its V repeats).
static func texture_speed(speed_m_s: float, repeat_length_m: float) -> float:
	return speed_m_s / maxf(repeat_length_m, 0.001)
