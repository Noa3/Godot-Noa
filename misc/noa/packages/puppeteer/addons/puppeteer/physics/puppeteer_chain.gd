class_name PuppeteerChain
extends RefCounted
## A chain of 1 to 8 rods that hangs from a root and swings: long hair, a ponytail, a skirt, a tail. It reports the angle of
## every rod and of the tip as numbers from -1 to 1 (1 = 45 degrees), which a figure feeds into sliders with key shapes.
##
## How it works (our own design on published methods): particles move by Verlet integration and the rods are distance
## constraints relaxed a few times per step, as in Jakobsen, "Advanced Character Physics" (GDC 2001), and Mueller et al.,
## "Position Based Dynamics" (2007). The root particle is pinned to the root, and one last sweep from the root outwards makes every
## rod exactly as long as it should be. Time runs in fixed steps (Fiedler, "Fix Your Timestep", 2004): a frame feeds the steps it
## needs and keeps the rest, and what is reported is blended between the last two steps, so the motion does not depend on the frame
## rate. When nothing moves and there is no wind the chain goes to sleep and a frame costs next to nothing.
##
## The chain lives in the space of its root: x to the right, y down. "Down" is the direction of gravity as the root sees it: a
## root tilted by an angle sees gravity tilted by the same angle, so the chain keeps hanging straight down in the world.
## The angle of a rod is measured from that direction, positive towards +x.
##
## Stiffness is how fast the whole chain swings back, as the frequency in Hz of a pendulum as long as the chain (this sets the
## strength of gravity; a chain of several rods also has faster, smaller swings on top of it).
##
## Configuration (a [Dictionary]): [code]segments[/code] 1..8, [code]length[/code] (total, in the units of the figure),
## [code]stiffness[/code] ("soft", "low", "mid", "high") or [code]frequency[/code] (Hz of the whole chain), [code]drag[/code] 0..1,
## [code]wind[/code] 0..1 (default 0), [code]intensity[/code] 0..2 (default 1), and optionally [code]damping[/code] (a damping ratio,
## 0..2, which replaces the one that [code]drag[/code] gives). Everything that sets the feel can be changed while the chain runs.

## One angle unit of the output: 1.0 is 45 degrees.
const NORM_45 := 4.0 / PI
## Length of one simulation step, in seconds.
const STEP := 1.0 / 120.0
## A frame longer than this counts as this long, so a loading hitch cannot throw the chain.
const MAX_DELTA := 0.1
## Pendulum frequency in Hz for the named stiffness.
const STIFFNESS_HZ := {"soft": 0.8, "low": 1.15, "mid": 1.8, "high": 2.8}

const _RELAX_PASSES := 6
const _MAX_SEGMENTS := 8
## The root may move at most this share of the chain length in one step; a bigger jump is crossed in several steps.
const _MAX_PIN_STEP := 0.25
const _WIND_PUSH := 0.45

var segments := 1
var length := 100.0
## Hz of the whole chain hanging (the stiffer, the faster it swings back).
var frequency := 1.8
var drag := 0.4
var wind := 0.0
var intensity := 1.0
## Damping ratio of the swing. Below 0 (the default) it follows [member drag]: 0.1 at drag 0 up to 0.9 at drag 1.
var damping := -1.0

var _rod := 100.0 # length of one rod
var _phase := 0.0
var _x := PackedFloat64Array() # particle 0 is the root, particle k the end of rod k - 1
var _y := PackedFloat64Array()
var _old_x := PackedFloat64Array()
var _old_y := PackedFloat64Array()
var _before_x := PackedFloat64Array() # positions before the last step, for blending
var _before_y := PackedFloat64Array()
var _shown_x := PackedFloat64Array() # what is reported: blended between the last two steps
var _shown_y := PackedFloat64Array()
var _leftover := 0.0
var _clock := 0.0
var _root_x := 0.0 # the root as given in the last frame
var _root_angle := 0.0
var _pin_x := 0.0 # where the pinned particle is now
var _have_root := false
var _asleep := false


func _init(config := {}, phase := 0.0) -> void:
	segments = clampi(int(config.get("segments", 1)), 1, _MAX_SEGMENTS)
	length = maxf(1.0, _finite(float(config.get("length", 100.0)), 100.0))
	var name := String(config.get("stiffness", "mid"))
	frequency = STIFFNESS_HZ.get(name, STIFFNESS_HZ["mid"])
	if config.has("frequency"):
		frequency = clampf(_finite(float(config["frequency"]), frequency), 0.1, 10.0)
	drag = clampf(_finite(float(config.get("drag", 0.4)), 0.4), 0.0, 1.0)
	wind = clampf(_finite(float(config.get("wind", 0.0)), 0.0), 0.0, 1.0)
	intensity = clampf(_finite(float(config.get("intensity", 1.0)), 1.0), 0.0, 2.0)
	if config.has("damping") and is_finite(float(config["damping"])):
		damping = clampf(float(config["damping"]), 0.0, 2.0)
	_phase = _finite(phase, 0.0)
	_rod = length / float(segments)
	for array: PackedFloat64Array in [_x, _y, _old_x, _old_y, _before_x, _before_y, _shown_x, _shown_y]:
		array.resize(segments + 1)
	reset()


## Back to rest: hanging straight down, no speed, and the next root value is taken as it is.
func reset() -> void:
	_leftover = 0.0
	_have_root = false
	_root_x = 0.0
	_root_angle = 0.0
	_pin_x = 0.0
	_asleep = true
	_hang(0.0, 0.0)


## Moves the chain on by [param delta] seconds. [param root_x] is how far the root has shifted (in the units of the figure),
## [param root_angle] how far it is tilted, in radians. Values that are not finite are ignored.
func step(delta: float, root_x: float, root_angle: float) -> void:
	if not is_finite(root_x) or not is_finite(root_angle):
		root_x = _root_x
		root_angle = _root_angle
	if not _have_root:
		_have_root = true
		_root_x = root_x
		_root_angle = root_angle
		_pin_x = root_x
		_hang(root_x, root_angle)
		_publish(0.0)
		return
	if not is_finite(delta) or delta <= 0.0:
		return
	delta = minf(delta, MAX_DELTA)
	root_x = clampf(root_x, -1.0e7, 1.0e7)
	root_angle = clampf(root_angle, -PI, PI)

	var moving := wind > 0.0 or root_x != _root_x or root_angle != _root_angle or not _asleep
	if not moving:
		_clock += delta
		return
	var from_x := _root_x
	var from_angle := _root_angle
	var before := _leftover # time already owed to the steps of earlier frames
	_leftover += delta
	var j := 0
	while _leftover >= STEP:
		_leftover -= STEP
		j += 1
		# the root moves in a straight line over the frame; every step sees the part of the movement that belongs to its moment
		var t := clampf((STEP * float(j) - before) / delta, 0.0, 1.0)
		_advance(lerpf(from_x, root_x, t), lerpf(from_angle, root_angle, t))
	_root_x = root_x
	_root_angle = root_angle
	_clock += delta
	_publish(_leftover / STEP)
	_check_sleep()


## The angle of rod [param k] (0 is the rod at the root), from -1 to 1 where 1 is 45 degrees, times the intensity.
func angle(k: int) -> float:
	k = clampi(k, 0, segments - 1)
	var dx := _shown_x[k + 1] - _shown_x[k]
	var dy := _shown_y[k + 1] - _shown_y[k]
	return clampf(atan2(dx, dy) * NORM_45 * intensity, -1.0, 1.0)


## The angle of the last rod.
func tip() -> float:
	return angle(segments - 1)


## Where joint [param k] is (0 is the root, [member segments] the free end), in the space of the root.
func joint(k: int) -> Vector2:
	k = clampi(k, 0, segments)
	return Vector2(_shown_x[k], _shown_y[k])


func _finite(value: float, fallback: float) -> float:
	return value if is_finite(value) else fallback


## Lays the chain out at rest: along the direction of gravity as the root sees it.
func _hang(root_x: float, root_angle: float) -> void:
	var down_x := sin(root_angle)
	var down_y := cos(root_angle)
	for i in segments + 1:
		_x[i] = root_x + down_x * _rod * float(i)
		_y[i] = down_y * _rod * float(i)
		_old_x[i] = _x[i]
		_old_y[i] = _y[i]
		_before_x[i] = _x[i]
		_before_y[i] = _y[i]
		_shown_x[i] = _x[i]
		_shown_y[i] = _y[i]


func _wind_wave() -> float:
	# two slow waves that never line up, between -1 and 1
	var a := sin(TAU * 0.31 * _clock + _phase)
	var b := sin(TAU * 0.83 * _clock + _phase * 1.7 + 1.3)
	return (a + 0.6 * b) / 1.6


func _advance(root_x: float, root_angle: float) -> void:
	for i in segments + 1:
		_before_x[i] = _x[i]
		_before_y[i] = _y[i]
	# the pinned particle follows the root, in slices when the root jumps
	var reach := length * _MAX_PIN_STEP
	var to_go := root_x - _pin_x
	_pin_x += clampf(to_go, -reach, reach)

	# gravity of a pendulum as long as the whole chain (it swings at sqrt(g / L) / (2 pi)); damping ratio from 0.1 (drag 0) to 0.9 (drag 1), as a loss of speed per step
	var omega := TAU * frequency
	var gravity := omega * omega * length # units per second squared
	var ratio := damping if damping >= 0.0 else 0.1 + 0.8 * drag
	var keep := exp(-2.0 * ratio * omega * STEP)
	var gx := sin(root_angle) * gravity
	var gy := cos(root_angle) * gravity
	if wind > 0.0:
		gx += wind * _WIND_PUSH * gravity * _wind_wave()
	var dt2 := STEP * STEP
	for i in range(1, segments + 1):
		var vx := (_x[i] - _old_x[i]) * keep
		var vy := (_y[i] - _old_y[i]) * keep
		_old_x[i] = _x[i]
		_old_y[i] = _y[i]
		_x[i] += vx + gx * dt2
		_y[i] += vy + gy * dt2
	_old_x[0] = _x[0]
	_old_y[0] = _y[0]
	_x[0] = _pin_x
	_y[0] = 0.0

	# relax the rods a few times, each correction shared by its two ends (the root does not give way)
	for pass_index in _RELAX_PASSES:
		for i in segments:
			var dx := _x[i + 1] - _x[i]
			var dy := _y[i + 1] - _y[i]
			var dist := sqrt(dx * dx + dy * dy)
			if dist < 1.0e-9:
				continue
			var error := (dist - _rod) / dist
			var share_a := 0.0 if i == 0 else 0.5
			var share_b := 1.0 if i == 0 else 0.5
			_x[i] += dx * error * share_a
			_y[i] += dy * error * share_a
			_x[i + 1] -= dx * error * share_b
			_y[i + 1] -= dy * error * share_b
	# one sweep from the root makes every rod exactly its length
	for i in segments:
		var ex := _x[i + 1] - _x[i]
		var ey := _y[i + 1] - _y[i]
		var edist := sqrt(ex * ex + ey * ey)
		if edist < 1.0e-9:
			ex = 0.0
			ey = 1.0
			edist = 1.0
		_x[i + 1] = _x[i] + ex / edist * _rod
		_y[i + 1] = _y[i] + ey / edist * _rod


## Reports a blend of the last two steps; [param blend] is how far the next step is under way, 0 to 1. The report runs one
## step behind the simulation, which is what lets it move smoothly in frames that do not complete a step.
func _publish(blend: float) -> void:
	var t := clampf(blend, 0.0, 1.0)
	for i in segments + 1:
		_shown_x[i] = lerpf(_before_x[i], _x[i], t)
		_shown_y[i] = lerpf(_before_y[i], _y[i], t)


## Sleeping: nothing moves and no wind, and every particle sits where gravity leaves it.
func _check_sleep() -> void:
	if wind > 0.0:
		_asleep = false
		return
	var calm := true
	var down_x := sin(_root_angle)
	var down_y := cos(_root_angle)
	for i in range(1, segments + 1):
		var speed := absf(_x[i] - _old_x[i]) + absf(_y[i] - _old_y[i])
		var off := absf(_x[i] - (_pin_x + down_x * _rod * float(i))) + absf(_y[i] - down_y * _rod * float(i))
		if speed > 1.0e-6 or off > 1.0e-4:
			calm = false
			break
	_asleep = calm and absf(_pin_x - _root_x) < 1.0e-9
