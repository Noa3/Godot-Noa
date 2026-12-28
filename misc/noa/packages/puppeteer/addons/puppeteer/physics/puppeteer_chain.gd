class_name PuppeteerChain
extends RefCounted
## A chain of 1 to 8 rods that hangs from a root and swings: long hair, a ponytail, a skirt, a tail. It is solved with
## position-based constraints (the rods keep their length), driven by how the root moves and tilts, and gives the angle of
## every rod and of the tip as numbers from -1 to 1 (1 = 45 degrees), which a figure feeds into sliders with key shapes.
##
## The simulation runs on a fixed step of 1/120 s whatever the frame rate: a frame carries the leftover time over (the output
## is interpolated between the last two steps, so 144 fps is as smooth as 60), the root input is interpolated across a frame,
## and one frame longer than [constant MAX_DELTA] counts as [constant MAX_DELTA]. So a chain looks the same at 30, 60 and 144
## frames per second and a hitch does not throw it.
##
## The method (rod chains by position-based constraints, outputs per rod and at the tip, stiffness as a pendulum frequency, the
## carry-over of the leftover time) follows layered-avatar-studio's physics (MIT, Tenshi Hinanawi); see THIRD_PARTY_NOTICES.md in
## the folder of the addon. The code is new.
##
## Configuration (a [Dictionary]): [code]segments[/code] 1..8, [code]length[/code] (total, in the units of the figure),
## [code]stiffness[/code] ("soft", "low", "mid", "high") or [code]frequency[/code] (Hz of the whole chain), [code]drag[/code] 0..1,
## [code]wind[/code] 0..1 (default 0), [code]intensity[/code] 0..2 (default 1).

const STEP := 1.0 / 120.0
const MAX_DELTA := 0.1
const ITERATIONS := 8
const NORM_45 := 4.0 / PI
const STIFFNESS_HZ := {"soft": 0.85, "low": 1.2, "mid": 2.0, "high": 3.2}

var segments := 1
var length := 100.0
## Hz of the whole chain hanging (the stiffer, the faster it swings back).
var frequency := 2.0
var drag := 0.4
var wind := 0.0
var intensity := 1.0

var _seg_len := 100.0
var _gravity := 0.0
var _damp := 1.0
var _x := PackedFloat64Array()
var _y := PackedFloat64Array()
var _vx := PackedFloat64Array()
var _vy := PackedFloat64Array()
var _prev := PackedFloat64Array() # angle of each rod before the last step
var _cur := PackedFloat64Array() # and after it
var _acc := 0.0
var _time := 0.0
var _phase := 0.0
var _root_x := 0.0
var _root_angle := 0.0
var _have_root := false
var _pin_x := 0.0 # where the root particle is now: it follows the root, but a jump is crossed in several steps


func _init(config := {}, phase := 0.0) -> void:
	segments = clampi(int(config.get("segments", 1)), 1, 8)
	length = maxf(1.0, float(config.get("length", 100.0)))
	if config.has("frequency"):
		frequency = clampf(float(config["frequency"]), 0.05, 20.0)
	else:
		frequency = float(STIFFNESS_HZ.get(String(config.get("stiffness", "mid")), 2.0))
	drag = clampf(float(config.get("drag", 0.4)), 0.0, 1.0)
	wind = clampf(float(config.get("wind", 0.0)), 0.0, 1.0)
	intensity = clampf(float(config.get("intensity", 1.0)), 0.0, 2.0)
	_phase = phase
	_seg_len = length / float(segments)
	var w0 := TAU * frequency
	_gravity = w0 * w0 * length
	var zeta := 0.15 + 0.6 * drag
	_damp = exp(-2.0 * zeta * w0 * STEP)
	reset()


func reset() -> void:
	_x.resize(segments + 1)
	_y.resize(segments + 1)
	_vx.resize(segments + 1)
	_vy.resize(segments + 1)
	_prev.resize(segments + 1)
	_cur.resize(segments + 1)
	for k in segments + 1:
		_x[k] = 0.0
		_y[k] = float(k) * _seg_len
		_vx[k] = 0.0
		_vy[k] = 0.0
		_prev[k] = 0.0
		_cur[k] = 0.0
	_acc = 0.0
	_time = 0.0
	_have_root = false
	_pin_x = 0.0
	_root_x = 0.0
	_root_angle = 0.0


## Moves time forward by [param delta] seconds. [param root_x] is how far the root has moved sideways (in figure units),
## [param root_angle] how far it is tilted (radians, positive = clockwise on the screen). The first call only places the root:
## a chain starts at rest wherever the root is.
func step(delta: float, root_x: float, root_angle: float) -> void:
	if not _have_root:
		_have_root = true
		_pin_x = root_x
		_root_x = root_x
		_root_angle = root_angle
	delta = clampf(delta, 0.0, MAX_DELTA) if is_finite(delta) else 0.0
	var from_x := _root_x
	var from_angle := _root_angle
	_root_x = root_x
	_root_angle = root_angle
	var total := _acc + delta
	var count := int(floor(total / STEP + 1e-9))
	for j in range(1, count + 1):
		# the root moves in a straight line over the frame: the same path whatever the frame rate
		var f := 1.0
		if delta > 0.0:
			f = clampf((float(j) * STEP - _acc) / delta, 0.0, 1.0)
		_substep(lerpf(from_x, root_x, f), lerpf(from_angle, root_angle, f))
	_acc = total - float(count) * STEP
	if _acc < 0.0:
		_acc = 0.0


## The angle of rod [param k] (0 = the one at the root) from -1 to 1 (1 = 45 degrees, positive = the tip swings to +x).
func angle(k: int) -> float:
	k = clampi(k, 0, segments - 1)
	var t := _acc / STEP
	var a := lerpf(_prev[k + 1], _cur[k + 1], t)
	return clampf(a * NORM_45 * intensity, -1.0, 1.0)


## The angle of the last rod: how far the tip is deflected.
func tip() -> float:
	return angle(segments - 1)


## Position of the joint [param k] (0 = the root, [member segments] = the tip), relative to the root, in figure units.
func joint(k: int) -> Vector2:
	k = clampi(k, 0, segments)
	return Vector2(_x[k], _y[k])


func _substep(root_x: float, root_angle: float) -> void:
	_time += STEP
	for k in range(1, segments + 1):
		_prev[k] = _cur[k]
	# gravity in the space of the root: it turns against the tilt of the root, so hanging hair drops back towards vertical
	var gx := _gravity * sin(root_angle)
	var gy := _gravity * cos(root_angle)
	var wind_force := 0.0
	if wind > 0.0:
		wind_force = wind * _gravity * 0.22 * (0.35 + _wind_wave(_time))
	var px := PackedFloat64Array()
	var py := PackedFloat64Array()
	px.resize(segments + 1)
	py.resize(segments + 1)
	for k in range(1, segments + 1):
		px[k] = _x[k]
		py[k] = _y[k]
		var wx := wind_force * (0.25 + 0.75 * float(k) / float(segments)) if wind_force != 0.0 else 0.0
		_vx[k] = _vx[k] * _damp + (gx + wx) * STEP
		_vy[k] = _vy[k] * _damp + gy * STEP
		_x[k] = px[k] + _vx[k] * STEP
		_y[k] = py[k] + _vy[k] * STEP
	# the root particle moves at most a quarter of the chain per step, so a jump of the input (a motion that starts, a slider
	# that is set) slides the root instead of tearing the rods apart
	var reach := length * 0.25
	_pin_x += clampf(root_x - _pin_x, -reach, reach)
	_x[0] = _pin_x
	_y[0] = 0.0
	for it in ITERATIONS:
		for k in range(1, segments + 1):
			var dx := _x[k] - _x[k - 1]
			var dy := _y[k] - _y[k - 1]
			var d := sqrt(dx * dx + dy * dy)
			if d < 1e-9:
				_x[k] = _x[k - 1]
				_y[k] = _y[k - 1] + _seg_len
				continue
			var diff := (d - _seg_len) / d
			if k == 1:
				_x[1] -= dx * diff
				_y[1] -= dy * diff
			else:
				var half := diff * 0.5
				_x[k - 1] += dx * half
				_y[k - 1] += dy * half
				_x[k] -= dx * half
				_y[k] -= dy * half
	for k in range(1, segments + 1):
		_vx[k] = (_x[k] - px[k]) / STEP
		_vy[k] = (_y[k] - py[k]) / STEP
		_cur[k] = atan2(_x[k] - _x[k - 1], _y[k] - _y[k - 1])


## A slow, irregular breeze from three sine waves between 0.2 and 0.6 Hz, different for every chain.
func _wind_wave(t: float) -> float:
	return (0.45 * sin(TAU * 0.23 * t + _phase)
			+ 0.35 * sin(TAU * 0.41 * t + _phase * 1.7 + 1.1)
			+ 0.2 * sin(TAU * 0.57 * t + _phase * 2.3 + 2.4))
