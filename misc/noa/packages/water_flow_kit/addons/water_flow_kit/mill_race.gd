class_name MillRace
extends RefCounted
## An undershot water wheel driven by the water that shoots out below a gate: the fall in front of the gate gives the speed of
## the jet, the opening of the gate the amount. The paddles turn best at a little under half the speed of the water.
## Numbers are the usual textbook ones for a wheel in a boarded channel.

## Losses at the edge of the gate, and how far the jet narrows behind it.
const LOSS := 0.95
const NARROWING := 0.61
## What an undershot wheel makes of the power in the water, and the best ratio of paddle speed to water speed.
const SHARE := 0.30
const PADDLE_RATIO := 0.45

## Fall of the water in front of the gate, metres.
var head := 1.0
## Flow through the gate, m3/s.
var flow := 0.2
## Width of the gate and the wheel, metres.
var width := 1.0
## Radius of the wheel to the paddles, metres.
var wheel_radius := 1.5


func _init(p_head := 1.0, p_flow := 0.2, p_width := 1.0, p_wheel_radius := 1.5) -> void:
	head = p_head
	flow = p_flow
	width = p_width
	wheel_radius = p_wheel_radius


## Speed of the water under the wheel, m/s.
func jet_speed() -> float:
	return LOSS * sqrt(2.0 * WaterFlow.GRAVITY * maxf(0.0, head))


## How far the gate has to be pulled up for this flow, metres (0 when there is no jet).
func gate_opening() -> float:
	var jet := jet_speed()
	return 0.0 if jet < 0.05 else flow / (NARROWING * width * jet)


## Turns of the wheel per minute.
func rpm() -> float:
	return PADDLE_RATIO * jet_speed() / (TAU * wheel_radius) * 60.0


## Angular speed of the wheel, radians per second (for a node that rotates it).
func angular_speed() -> float:
	return rpm() * TAU / 60.0


## Power in the water, kW.
func gross_power_kw() -> float:
	return WaterFlow.GRAVITY * flow * maxf(0.0, head)


## Power that reaches the shaft, kW.
func shaft_power_kw() -> float:
	return gross_power_kw() * SHARE
