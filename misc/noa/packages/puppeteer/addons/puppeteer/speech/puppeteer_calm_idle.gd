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
## Our own design. Each action (a glance or a gesture) is written down as a short script of timed targets for the springs; the
## clock plays the script and, when it has run out and the rest is over, draws the next action. The random numbers are drawn
## only when an action is planned, never per frame, so the same seed gives the same idle at any frame rate.

## Rest after a pointer, a motion or a slider lets go, in seconds.
const RESUME := 1.3
## The head starts to follow a glance this long after the eyes, in seconds.
const HEAD_DELAY := 0.3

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

# the five springs, in the order of the outputs above
const _GAZE_X := 0
const _GAZE_Y := 1
const _HEAD_X := 2
const _HEAD_Y := 3
const _HEAD_Z := 4
## Seconds a spring takes to settle (the eyes are quick, the head is slow).
const _SETTLE := [0.5, 0.5, 0.9, 0.4, 0.55]
## Biggest time that one call counts, so a hitch does not play a whole minute of script at once.
const _MAX_STEP := 0.25
## After a glance or gesture the springs get this long to come home before the rest is counted.
const _SETTLE_AFTER := 0.6

var _rng := RandomNumberGenerator.new()
var _clock := 0.0
var _next_action := 0.0 # the time the next action is planned
var _script: Array = [] # steps still to play: [time, spring, target], in order of time
var _last_side := 0
var _acted := false # there has been a glance; gestures come only after it
var _pos := PackedFloat32Array([0.0, 0.0, 0.0, 0.0, 0.0])
var _vel := PackedFloat32Array([0.0, 0.0, 0.0, 0.0, 0.0])
var _goal := PackedFloat32Array([0.0, 0.0, 0.0, 0.0, 0.0])


func _init(seed_value := 0) -> void:
	_rng.seed = seed_value
	_next_action = _between(rest)


## Moves on by [param delta] seconds. [param held] = something else drives the figure (the pointer, a motion): everything returns
## to the center and nothing new starts until [constant RESUME] after it lets go.
func step(delta: float, held := false) -> void:
	if not is_finite(delta) or delta <= 0.0:
		return
	delta = minf(delta, _MAX_STEP)
	var end := _clock + delta
	if held:
		_script.clear()
		_goal.fill(0.0)
		_next_action = end + RESUME
		_run_springs(delta)
		_clock = end
	else:
		# play the frame in pieces that end at the moment of each step of the script, so that a step starts exactly on time
		# whatever the frame rate
		while true:
			var due := end
			var planning := false
			if not _script.is_empty():
				due = minf(end, maxf(_clock, float((_script[0] as Array)[0])))
			elif _next_action < end:
				due = maxf(_clock, _next_action)
				planning = true
			if due > _clock:
				_run_springs(due - _clock)
				_clock = due
			if planning:
				_plan()
			elif not _script.is_empty() and float((_script[0] as Array)[0]) <= _clock:
				var play: Array = _script.pop_front()
				_goal[int(play[1])] = float(play[2])
			else:
				break
	gaze_x = _out(_GAZE_X)
	gaze_y = _out(_GAZE_Y)
	head_x = _out(_HEAD_X)
	head_y = _out(_HEAD_Y)
	head_z = _out(_HEAD_Z)


## True while nothing moves: no action is playing and every spring is home.
func is_at_rest() -> bool:
	if not _script.is_empty():
		return false
	for i in 5:
		if absf(_goal[i]) > 0.0 or absf(_pos[i]) > 0.002 or absf(_vel[i]) > 0.01:
			return false
	return true


func _between(range_: Vector2) -> float:
	var low := minf(range_.x, range_.y)
	var high := maxf(range_.x, range_.y)
	return _rng.randf_range(maxf(0.0, low), maxf(0.0, high))


func _run_springs(dt: float) -> void:
	for i in 5:
		_advance(i, dt)


func _out(i: int) -> float:
	return clampf(_pos[i], -1.0, 1.0) if amount > 0.0 else 0.0


## Plans the next action, from now, as a script.
func _plan() -> void:
	var glance := not _acted or not gestures or _rng.randf() < 0.55
	var length := _plan_glance() if glance else _plan_gesture()
	_acted = true
	_next_action = _clock + length + _SETTLE_AFTER + _between(rest)


## A glance to one side (mostly the other side than last time); the eyes go first, the head follows later and less far. Returns
## how long the script runs.
func _plan_glance() -> float:
	var side := 1 if _rng.randf() < 0.5 else -1
	if _last_side != 0 and _rng.randf() < 0.7:
		side = -_last_side
	_last_side = side
	var scale := clampf(amount, 0.0, 1.0)
	var eyes := side * _rng.randf_range(0.45, 0.9) * scale
	var up := _rng.randf_range(-0.3, 0.25) * scale
	var follow := _rng.randf_range(0.3, 0.55)
	var tilt := side * _rng.randf_range(0.05, 0.25) * scale
	var held_for := _between(hold)
	var at := _clock
	_put(at, _GAZE_X, eyes)
	_put(at, _GAZE_Y, up)
	_put(at + HEAD_DELAY, _HEAD_X, eyes * follow)
	_put(at + HEAD_DELAY, _HEAD_Z, tilt)
	var back := at + held_for
	_put(back, _GAZE_X, 0.0)
	_put(back, _GAZE_Y, 0.0)
	_put(back + HEAD_DELAY, _HEAD_X, 0.0)
	_put(back + HEAD_DELAY, _HEAD_Z, 0.0)
	return held_for + HEAD_DELAY


## A small gesture of the head only: a tilt, a nod or a shake. Returns how long the script runs.
func _plan_gesture() -> float:
	var scale := clampf(amount, 0.0, 1.0)
	var kind := _rng.randi_range(0, 2)
	var at := _clock
	if kind == 0: # tilt and hold
		var side := 1.0 if _rng.randf() < 0.5 else -1.0
		var hold_for := _rng.randf_range(0.8, 1.6)
		_put(at, _HEAD_Z, side * _rng.randf_range(0.3, 0.6) * scale)
		_put(at + hold_for, _HEAD_Z, 0.0)
		return hold_for
	if kind == 1: # nod: down, up a little, down, home
		var depth := _rng.randf_range(0.3, 0.5) * scale
		var beat := _rng.randf_range(0.22, 0.34)
		for n in 4:
			_put(at + beat * float(n), _HEAD_Y, depth * (1.0 if n % 2 == 0 else 0.15))
		_put(at + beat * 4.0, _HEAD_Y, 0.0)
		return beat * 4.0
	# shake: left and right, each a little less
	var swing := _rng.randf_range(0.3, 0.5) * scale
	var sign_ := 1.0 if _rng.randf() < 0.5 else -1.0
	var gap := _rng.randf_range(0.26, 0.38)
	for n in 4:
		_put(at + gap * float(n), _HEAD_X, sign_ * swing * pow(0.75, n))
		sign_ = -sign_
	_put(at + gap * 4.0, _HEAD_X, 0.0)
	return gap * 4.0


## Adds a step to the script, keeping it in order of time (steps at the same time keep the order they were added).
func _put(time: float, spring: int, target: float) -> void:
	var at := _script.size()
	while at > 0 and float((_script[at - 1] as Array)[0]) > time:
		at -= 1
	_script.insert(at, [time, spring, target])


## One spring, solved exactly for a step of [param dt]: critically damped, so it never overshoots, whatever the step.
func _advance(i: int, dt: float) -> void:
	var omega := 6.0 / float(_SETTLE[i])
	var offset := _pos[i] - _goal[i]
	var carry := _vel[i] + omega * offset
	var decay := exp(-omega * dt)
	_pos[i] = _goal[i] + (offset + carry * dt) * decay
	_vel[i] = (_vel[i] - omega * carry * dt) * decay
