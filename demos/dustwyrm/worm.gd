extends RefCounted
## One worm: movement, the trail it leaves and the body segments computed from it.

const Terrain = preload("res://terrain.gd")

const TRAIL_STEP := 0.6
const TRAIL_CAP := 1100
const MIN_LEN := 22.0
const MAX_LEN := 480.0
const BASE_SPEED := 19.0
const SURGE_SPEED := 33.0
const GRAVITY := 24.0
const SURGE_COST := 34.0
const ENERGY_REGEN := 12.0
const DIVE_TIME := 2.4
const DIVE_COOLDOWN := 9.0

var id := 0
var wname := ""
var is_player := false
var alive := true
var color := Color(0.9, 0.8, 0.6)
var accent := Color(1.0, 0.77, 0.27)

var pos := Vector3.ZERO
var heading := 0.0
var steer := 0.0
var length := MIN_LEN
var speed := BASE_SPEED
var want_surge := false
var want_drift := false
var surging := false
var drifting := false
var energy := 100.0
var dive_t := 0.0
var dive_cd := 0.0
var dive_amt := 0.0
var kills := 0
var age := 0.0
var tilt := 0.0
var vy := 0.0
var airborne := false
var air_t := 0.0
var landed := 0.0   # >0 for one step after touching down: the impact speed
var ground_y := 0.0
var sink := 0.0
var spawn_protect := 0.0

var trail := PackedVector3Array()
var trail_i := 0
var trail_n := 0
var frac := 0.0

var seg_n := 0
var seg_pos := PackedVector3Array()
var seg_rad := PackedFloat32Array()
var seg_fwd := PackedVector3Array()

var ai := {}


func _init() -> void:
	trail.resize(TRAIL_CAP)
	seg_pos.resize(256)
	seg_rad.resize(256)
	seg_fwd.resize(256)


func radius() -> float:
	return clampf(1.3 + 0.12 * sqrt(length), 1.5, 4.6)


func spacing() -> float:
	return radius() * 0.62


func score() -> int:
	return int((length - MIN_LEN) * 10.0)


func forward() -> Vector3:
	return Vector3(cos(heading), 0.0, sin(heading))


func is_diving() -> bool:
	return dive_t > 0.0


func is_hidden_underground() -> bool:
	return dive_amt > 0.6


func reset(p: Vector3, h: float, len: float) -> void:
	alive = true
	heading = h
	length = len
	speed = BASE_SPEED
	energy = 100.0
	dive_t = 0.0
	dive_cd = 0.0
	dive_amt = 0.0
	kills = 0
	age = 0.0
	spawn_protect = 3.0
	pos = Vector3(p.x, Terrain.height(p.x, p.z), p.z)
	vy = 0.0
	airborne = false
	air_t = 0.0
	landed = 0.0
	sink = 0.0
	ground_y = pos.y
	var f := forward()
	trail_i = 0
	trail_n = 0
	var cnt := int(MAX_LEN / TRAIL_STEP) + 4
	cnt = mini(cnt, int((len + 40.0) / TRAIL_STEP))
	for i in range(cnt - 1, -1, -1):
		var q := pos - f * (i * TRAIL_STEP + 0.01)
		q.y = Terrain.height(q.x, q.z)
		_push(q)
	frac = 0.01


func _push(p: Vector3) -> void:
	trail_i = (trail_i + 1) % TRAIL_CAP
	trail[trail_i] = p
	trail_n = mini(trail_n + 1, TRAIL_CAP)


func trail_at(j: int) -> Vector3:
	return trail[(trail_i - j + TRAIL_CAP) % TRAIL_CAP]


func step(dt: float) -> void:
	age += dt
	spawn_protect = maxf(0.0, spawn_protect - dt)
	# dive
	if dive_t > 0.0:
		dive_t -= dt
	dive_cd = maxf(0.0, dive_cd - dt)
	var dive_target := 0.82 if dive_t > 0.0 else 0.0
	dive_amt = move_toward(dive_amt, dive_target, dt * 2.6)
	# input state
	drifting = want_drift and not surging
	surging = want_surge and energy > 4.0 and dive_t <= 0.0
	if surging:
		energy = maxf(0.0, energy - SURGE_COST * dt)
	else:
		energy = minf(100.0, energy + ENERGY_REGEN * dt)
	# steering: bigger worms turn a little slower
	var turn := 2.5 / (1.0 + 0.11 * (radius() - 1.8))
	if drifting:
		turn *= 1.5
	heading += clampf(steer, -1.0, 1.0) * turn * dt
	tilt = lerpf(tilt, clampf(steer, -1.0, 1.0), minf(1.0, dt * 6.0))
	var target := SURGE_SPEED if surging else BASE_SPEED
	if drifting:
		target *= 0.9
	if dive_t > 0.0:
		target *= 0.85
	speed = lerpf(speed, target, minf(1.0, dt * 3.0))
	var f := forward()
	pos.x += f.x * speed * dt
	pos.z += f.z * speed * dt
	_vertical(dt)
	# lay down trail points at exact spacing; they carry the head's height, so
	# the body follows the path the head flew
	var guard := 0
	while guard < 8:
		var last := trail_at(0)
		var dx := pos.x - last.x
		var dz := pos.z - last.z
		var d := sqrt(dx * dx + dz * dz)
		if d < TRAIL_STEP:
			frac = d
			break
		var q := Vector3(last.x + dx / d * TRAIL_STEP, 0.0, last.z + dz / d * TRAIL_STEP)
		var gq := Terrain.height(q.x, q.z)
		q.y = maxf(gq, lerpf(last.y, pos.y, TRAIL_STEP / d))
		_push(q)
		guard += 1


## Vertical motion: ride the ground, but leave it at crests (ballistic arc) and
## land with an impact. Gravity is gentle so jumps feel like gliding.
func _vertical(dt: float) -> void:
	landed = 0.0
	var gy := Terrain.height(pos.x, pos.z)
	var prev_gy := ground_y
	ground_y = gy
	sink = move_toward(sink, 0.0, dt * 3.0)
	if not airborne:
		# velocity the ground would impose on us
		var gvy := (gy - prev_gy) / maxf(dt, 0.0001)
		vy = gvy
		pos.y = gy
		# the ground falls away faster than gravity can pull us: take off
		var next_gy := Terrain.height(pos.x + cos(heading) * speed * 0.05, pos.z + sin(heading) * speed * 0.05)
		var drop_v := (next_gy - gy) / 0.05
		if drop_v < gvy - GRAVITY * 0.05 - 1.0 and gvy > 1.5:
			airborne = true
			air_t = 0.0
			vy = gvy * 0.9
	if airborne:
		air_t += dt
		var g := GRAVITY * (0.8 if surging else 1.0)
		vy -= g * dt
		pos.y += vy * dt
		if pos.y <= gy:
			var impact := -vy
			pos.y = gy
			airborne = false
			vy = 0.0
			if air_t > 0.18:
				landed = maxf(impact, 1.0)
				sink = clampf(impact * 0.03, 0.0, 0.9)



func start_dive() -> bool:
	if dive_t > 0.0 or dive_cd > 0.0 or not alive:
		return false
	dive_t = DIVE_TIME
	dive_cd = DIVE_COOLDOWN
	return true


func grow(amount: float) -> void:
	length = minf(MAX_LEN, length + amount)


## Position on the body at distance d (metres) behind the head, y = ground height.
func point_at(d: float) -> Vector3:
	var dd := d - frac
	if dd <= 0.0:
		var t := d / maxf(frac, 0.001)
		return pos.lerp(trail_at(0), t)
	var j := dd / TRAIL_STEP
	var i := int(j)
	if i + 1 >= trail_n:
		return trail_at(trail_n - 1)
	return trail_at(i).lerp(trail_at(i + 1), j - float(i))


func taper(t: float) -> float:
	return 1.0 - 0.7 * smoothstep(0.5, 1.0, t)


func compute_segments(time: float) -> void:
	var r := radius()
	var sp := spacing()
	var n := mini(int(length / sp) + 1, 250)
	seg_n = n
	var sway_amp := r * 0.1 * clampf(speed / BASE_SPEED, 0.0, 1.8)
	var dive_drop := dive_amt * r * 1.7
	var prev_raw := pos
	for k in n:
		var d := k * sp
		var p := point_at(d)
		var t := float(k) / maxf(1.0, float(n - 1))
		var rad := r * taper(t) * (0.9 if k == 0 else 1.0)
		var tx := prev_raw.x - p.x
		var tz := prev_raw.z - p.z
		var tl := maxf(0.0001, sqrt(tx * tx + tz * tz))
		var sway := sin(time * 2.6 - d * 0.22 + float(id)) * sway_amp * (0.3 + t) if k > 0 else 0.0
		var rise := 0.5 + 0.06 * sin(time * 2.0 - d * 0.3)
		var sunk := sink * r * (1.0 - smoothstep(0.0, 0.5, t))
		seg_pos[k] = Vector3(p.x - tz / tl * sway, p.y + rad * rise - dive_drop + 0.2 - sunk, p.z + tx / tl * sway)
		seg_rad[k] = rad
		prev_raw = p
	for k in range(1, n):
		seg_fwd[k] = (seg_pos[k - 1] - seg_pos[k]).normalized()
	seg_fwd[0] = seg_fwd[1] if n > 1 else forward()
