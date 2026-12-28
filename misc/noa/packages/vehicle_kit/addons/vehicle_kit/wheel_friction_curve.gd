class_name WheelFrictionCurve
extends Resource
## The tyre friction curve of a WheelCollider3D, with the five values of Unity's WheelFrictionCurve.
##
## The curve gives the grip (a multiple of the load on the wheel) for a slip value. It rises from 0 to
## [member extremum_value] at [member extremum_slip], falls to [member asymptote_value] at
## [member asymptote_slip] and stays there for more slip. [member stiffness] scales the whole curve.

## The slip where the tyre has the most grip.
@export_range(0.001, 10.0, 0.001, "or_greater") var extremum_slip := 0.4:
	set(value):
		extremum_slip = maxf(value, 0.001)
## The grip at [member extremum_slip].
@export_range(0.0, 10.0, 0.01, "or_greater") var extremum_value := 1.0
## The slip where the grip has dropped to [member asymptote_value].
@export_range(0.001, 20.0, 0.001, "or_greater") var asymptote_slip := 0.8:
	set(value):
		asymptote_slip = maxf(value, 0.001)
## The grip of a sliding tyre.
@export_range(0.0, 10.0, 0.01, "or_greater") var asymptote_value := 0.5
## Multiplies the grip. 0 switches the tyre off in this direction.
@export_range(0.0, 10.0, 0.01, "or_greater") var stiffness := 1.0


## Unity's defaults for the forward direction.
static func make_forward() -> WheelFrictionCurve:
	return WheelFrictionCurve.new()


## Unity's defaults for the sideways direction.
static func make_sideways() -> WheelFrictionCurve:
	var curve := WheelFrictionCurve.new()
	curve.extremum_slip = 0.2
	curve.extremum_value = 1.0
	curve.asymptote_slip = 0.5
	curve.asymptote_value = 0.75
	return curve


## The grip for a slip value (the sign of the slip does not matter), including [member stiffness].
func evaluate(slip: float) -> float:
	var s := absf(slip)
	var value: float
	if s <= extremum_slip:
		var t := s / extremum_slip
		value = extremum_value * (1.0 - (1.0 - t) * (1.0 - t))
	elif s < asymptote_slip:
		var t := (s - extremum_slip) / maxf(asymptote_slip - extremum_slip, 0.0001)
		value = extremum_value + (asymptote_value - extremum_value) * t * t * (3.0 - 2.0 * t)
	else:
		value = asymptote_value
	return value * stiffness


## The largest grip the curve can give, including [member stiffness].
func max_value() -> float:
	return maxf(extremum_value, asymptote_value) * stiffness
