class_name PuppeteerCalmIdle
extends RefCounted
## A calm standing idle for a figure: slow glances where the eyes lead and the head follows a little later in the same
## direction, small head gestures (tilt, nod, shake) between the glances, and long rests. It only calculates; the figure
## applies the values (see [member PuppeteerFigure.calm_idle]).
##
## All outputs are -1..1 (a share of the range of the matching parameter): [member gaze_x], [member gaze_y] for the eyes,
## [member head_x], [member head_y], [member head_z] for the head (angle x = turn, y = nod, z = tilt). Everything runs on
## time, not on frames, and moves on critically damped springs that are solved exactly: the same at 30 or 144 frames per
## second, and a long frame (a loading hitch) never overshoots.
##
## The idea is that of layered-avatar-studio's "calm idle" (MIT, Tenshi Hinanawi), written again for Puppeteer: see
## THIRD_PARTY_NOTICES.md in this folder's parent.

## Rest after a pointer, a motion or a slider lets go, in seconds.
const RESUME := 1.5
## The head starts to follow a glance this long after the eyes, in seconds.
const HEAD_DELAY := 0.25

## Seconds between two actions at rest: [min, max].
var rest := Vector2(2.5, 6.0)
## Seconds a glance is held: [min, max].
var hold := Vector2(1.6, 4.0)
## 0..1: how far the head and eyes go.
var amount := 1.0
## False = no gestures, only glances.
var gestures := true

var gaze_x := 0.0
var gaze_y := 0.0
var head_x := 0.0
var head_y := 0.0
var head_z := 0.0

var _rng := RandomNumberGenerator.new()
var _time := 0.0
var _until := 0.0
var _side := 0
var _glances := 0
var _head_at := -1.0
var _head_target := Vector2.ZERO # x = turn, y = tilt
var _shake: Array = [] # [time, value] steps still to come
var _pulse: Array = [] # [time, axis ("y" or "z"), value]
var _spring_pos := PackedFloat32Array([0.0, 0.0, 0.0, 0.0, 0.0]) # gaze x, gaze y, head x, head y, head z
var _spring_vel := PackedFloat32Array([0.0, 0.0, 0.0, 0.0, 0.0])
var _target := PackedFloat32Array([0.0, 0.0, 0.0, 0.0, 0.0])
var _speed := PackedFloat32Array([0.15, 0.15, 0.55, 0.4, 0.4]) # seconds to settle, per spring


func _init(seed_value := 0) -> void:
	if seed_value == 0:
		_rng.randomize()
	else:
		_rng.seed = seed_value
	_until = RESUME + _rng.randf_range(rest.x, rest.y) * 0.5


## Moves time forward by [param delta] seconds. [param held] = something else moves the head or the eyes (the pointer, a
## motion, a slider): everything goes back to the centre and waits.
func step(delta: float, held := false) -> void:
	delta = clampf(delta, 0.0, 10.0)
	_time += delta
	if held:
		for k in 5:
			_target[k] = 0.0
		_head_at = -1.0
		_shake.clear()
		_pulse.clear()
		_side = 0
		_until = maxf(_until, _time + RESUME)
	else:
		_schedule()
	for k in 5:
		_solve(k, delta)
	gaze_x = _spring_pos[0] * amount
	gaze_y = _spring_pos[1] * amount
	head_x = _spring_pos[2] * amount
	head_y = _spring_pos[3] * amount
	head_z = _spring_pos[4] * amount


## True while nothing has left the centre by more than a hair (the figure then writes nothing).
func is_at_rest() -> bool:
	for k in 5:
		if absf(_spring_pos[k]) > 0.002 or absf(_target[k]) > 0.0:
			return false
	return true


func _schedule() -> void:
	if _head_at >= 0.0 and _time >= _head_at:
		_target[2] = _head_target.x
		_target[4] = _head_target.y
		_head_at = -1.0
	while not _shake.is_empty() and _time >= float((_shake[0] as Array)[0]):
		_target[2] = float((_shake[0] as Array)[1])
		_shake.pop_front()
	while not _pulse.is_empty() and _time >= float((_pulse[0] as Array)[0]):
		var p: Array = _pulse.pop_front()
		_target[3 if p[1] == "y" else 4] = float(p[2])
	if _time < _until:
		return
	# An action starts at its nominal time, not at the frame that notices it, so the sequence does not depend on the
	# frame rate (a late frame must not push every later action back).
	var at := _until
	if _side == 0:
		var gesture := gestures and _rng.randf() < (0.9 if _glances > 0 else 0.5)
		if gesture:
			_gesticulate(at)
		else:
			_look(1 if _rng.randf() < 0.5 else -1, at)
			_glances += 1
	else:
		# after the hold: look back, or across to the other side now and then
		_look(-_side if _rng.randf() < 0.3 else 0, at)


func _look(side: int, at: float) -> void:
	var size := 0.7 + 0.3 * _rng.randf() if side != 0 else 0.0
	var cross := side != 0 and _side != 0
	_target[0] = float(side) * size * 0.9
	_target[1] = 0.0 if side == 0 else (_rng.randf() - 0.35) * 0.3
	_speed[0] = 0.25 if cross else 0.15
	_head_target = Vector2(float(side) * size * 0.4, float(side) * size * 0.12 * (1.0 if _rng.randf() < 0.5 else -1.0))
	_head_at = at + HEAD_DELAY
	_side = side
	if side == 0:
		_until = at + 1.0 + _rng.randf_range(rest.x, rest.y)
	else:
		_until = at + (1.4 if cross else 1.0) + _rng.randf_range(hold.x, hold.y)


func _gesticulate(at: float) -> void:
	_glances = 0
	var kind := _rng.randi() % 3
	var dir := 1.0 if _rng.randf() < 0.5 else -1.0
	match kind:
		0: # tilt
			_pulse = [[at, "z", dir * 0.45], [at + 1.1, "z", 0.0]]
			_until = at + 1.8 + _rng.randf_range(rest.x, rest.y)
		1: # nod
			_pulse = [[at, "y", -0.4], [at + 0.35, "y", 0.1], [at + 0.7, "y", 0.0]]
			_until = at + 1.2 + _rng.randf_range(rest.x, rest.y)
		_: # small shake
			_shake = [[at, dir * 0.3], [at + 0.3, -dir * 0.3], [at + 0.6, dir * 0.18], [at + 0.9, 0.0]]
			_until = at + 1.4 + _rng.randf_range(rest.x, rest.y)


## Critically damped spring, solved exactly for any step: no overshoot, no blow-up with a long frame.
func _solve(k: int, dt: float) -> void:
	if dt <= 0.0:
		return
	var w := 2.0 / maxf(0.01, _speed[k])
	var x := _spring_pos[k] - _target[k]
	var v := _spring_vel[k]
	var e := exp(-w * dt)
	var t := v + w * x
	_spring_pos[k] = _target[k] + (x + t * dt) * e
	_spring_vel[k] = (v - w * t * dt) * e
