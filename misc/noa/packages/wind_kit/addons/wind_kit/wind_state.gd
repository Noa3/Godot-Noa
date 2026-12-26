class_name WindState
extends RefCounted
## One frame of wind. [member direction] is the horizontal unit vector (x, z) the air moves TO.
## Strength is a "wind feel", roughly in m/s: about 1.4 to 3.8 in fair weather (the gusts move it
## inside that range), up to about 12 in a full storm.

var direction := Vector2(1.0, 0.0)
var strength := 1.4
var turbulence := 0.6
var gust_wavelength := 55.0
var gust_speed := 4.0
var gustiness := 0.35


## The direction as a 3D vector (y = 0).
func direction3() -> Vector3:
	return Vector3(direction.x, 0.0, direction.y)


## Compass bearing in degrees the wind blows TOWARDS (0 = north = -z, 90 = east = +x).
func bearing_to_degrees() -> float:
	return fposmod(rad_to_deg(atan2(direction.x, -direction.y)), 360.0)
