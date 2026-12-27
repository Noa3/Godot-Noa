class_name FaceRig
extends Node
## Drives the blend shapes (34 FACS-like MakeHuman units), eyes, blinks, breathing and a 15 second sequence:
## he listens, hears something, recognises someone, and smiles. Everything is a pure function of time, so it works
## for real-time play and for frame-exact offline recording.

const SEQ_LENGTH := 15.0

var head: MeshInstance3D
var eye_l: Node3D
var eye_r: Node3D
var head_root: Node3D
var _shape_index := {}
var _blink_times: Array[float] = []
var _rng := RandomNumberGenerator.new()
var eye_rest_l := Basis()
var eye_rest_r := Basis()
var head_rest := Transform3D()
## Meshes with a "Blink" morph target (assets_v21_blink: Head, Lashes, lid rims and lines move with one function); -1 = follow the blink pattern, else a fixed value for tests.
var blink_meshes: Array = []
var blink_override := -1.0
## Called after the blend shapes are set, so a wrinkle driver can read the weights.
signal weights_changed(weights: Dictionary)

func setup(p_head: MeshInstance3D, p_eye_l: Node3D, p_eye_r: Node3D, p_head_root: Node3D) -> void:
	head = p_head
	eye_l = p_eye_l
	eye_r = p_eye_r
	head_root = p_head_root
	for i in head.mesh.get_blend_shape_count():
		_shape_index[String(head.mesh.get_blend_shape_name(i))] = i
	eye_rest_l = eye_l.transform.basis
	eye_rest_r = eye_r.transform.basis
	head_rest = head_root.transform
	_rng.seed = 20261226
	# natural blink pattern: roughly every 3.5 s (+- 1.2 s), one double blink, none during the smile peak
	var t := 1.1
	while t < SEQ_LENGTH:
		_blink_times.append(t)
		t += 3.3 + _rng.randf_range(-1.1, 1.3)
	_blink_times.append(_blink_times[1] + 0.28) # double blink

func has_shape(n: String) -> bool:
	return _shape_index.has(n)

static func _ss(a: float, b: float, x: float) -> float:
	var t := clampf((x - a) / (b - a), 0.0, 1.0)
	return t * t * (3.0 - 2.0 * t)

## Piecewise smooth curve through (time, value) keys.
static func _curve(keys: Array, t: float) -> float:
	if t <= keys[0][0]:
		return keys[0][1]
	for i in range(keys.size() - 1):
		if t < keys[i + 1][0]:
			return lerpf(keys[i][1], keys[i + 1][1], _ss(keys[i][0], keys[i + 1][0], t))
	return keys[keys.size() - 1][1]

func _blink(t: float) -> float:
	# close 90 ms, hold 40 ms, open 170 ms (slower opening, like real blinks)
	var v := 0.0
	for bt in _blink_times:
		var d := t - bt
		if d > -0.01 and d < 0.3:
			var c := _ss(0.0, 0.09, d) * (1.0 - _ss(0.13, 0.30, d))
			v = maxf(v, c)
	return v

func weights_at(t: float) -> Dictionary:
	var w := {}
	# --- the story (time in seconds)
	# 0-3.2 listens: neutral, slightly furrowed, attention on something to the left of the camera
	# 3.2-4.6 hears something: inner brows up, eyes widen a little, lips part
	# 4.6-6.3 recognises: brows up, gaze snaps to camera, mouth opens a bit (breath in)
	# 6.3-9.0 the smile grows (corner puller, cheek raise, eye squint), asymmetric
	# 9.0-12.5 holds, small variations; 12.5-15 relaxes to a warm closed smile
	var surprise := _curve([[0, 0], [3.2, 0], [4.4, 0.55], [5.4, 1.0], [6.4, 0.55], [8.0, 0.1], [15, 0.0]], t)
	var smile_l := _curve([[0, 0], [6.0, 0], [7.4, 0.6], [8.6, 1.0], [10.5, 0.92], [12.2, 1.0], [13.8, 0.7], [15, 0.62]], t)
	var smile_r := _curve([[0, 0], [6.25, 0], [7.7, 0.55], [8.9, 0.92], [10.5, 0.85], [12.2, 0.93], [13.8, 0.66], [15, 0.58]], t)
	var furrow := _curve([[0, 0.35], [3.0, 0.5], [4.4, 0.1], [6.5, 0.0], [15, 0.0]], t)
	var breath_in := _curve([[0, 0], [4.7, 0], [5.4, 1], [6.2, 0.3], [7.0, 0]], t)
	var talk_part := _curve([[0, 0], [9.2, 0], [9.6, 1], [10.1, 0], [11.0, 0], [11.6, 0.5], [12.2, 0.0]], t)
	var blink := _blink(t)
	var breathe := sin(t * TAU * 0.24)
	# brows
	w["eyebrows-left-inner-up"] = 0.35 * surprise + 0.10 * furrow + 0.05 * (1 + sin(t * 1.7))
	w["eyebrows-right-inner-up"] = 0.30 * surprise + 0.14 * furrow
	w["eyebrows-left-up"] = 0.55 * surprise + 0.06 * smile_l
	w["eyebrows-right-up"] = 0.70 * surprise + 0.04 * smile_r
	w["eyebrows-left-extern-up"] = 0.25 * surprise
	w["eyebrows-right-extern-up"] = 0.30 * surprise
	w["eyebrows-left-down"] = 0.55 * furrow
	w["eyebrows-right-down"] = 0.45 * furrow
	# eyes: blink + widen when surprised, squint when smiling (Duchenne)
	var open_l := 0.35 * surprise
	var open_r := 0.4 * surprise
	w["eye-left-opened-up"] = open_l * (1.0 - blink)
	w["eye-right-opened-up"] = open_r * (1.0 - blink)
	w["eye-left-closure"] = clampf(blink * 1.0 + 0.12 * furrow, 0.0, 1.0)
	w["eye-right-closure"] = clampf(blink * 1.0 + 0.10 * furrow, 0.0, 1.0)
	w["eye-left-slit"] = 0.65 * smile_l * (1.0 - blink)
	w["eye-right-slit"] = 0.55 * smile_r * (1.0 - blink)
	# mouth
	w["mouth-corner-puller"] = 0.5 * (smile_l + smile_r) * 1.15
	w["mouth-upward-retraction"] = 0.35 * smile_l + 0.28 * smile_r
	w["mouth-elevation"] = 0.18 * (smile_l + smile_r)
	w["mouth-open"] = 0.10 * breath_in + 0.07 * talk_part + 0.04 * (1 + breathe) * 0.5 + 0.06 * surprise
	w["mouth-parling"] = 0.25 * breath_in + 0.18 * surprise
	w["mouth-compression"] = 0.20 * furrow * (1.0 - smile_l)
	w["mouth-retraction"] = 0.12 * smile_l
	w["mouth-depression"] = 0.10 * furrow
	# nose: flares with the breath, wrinkles with the smile
	w["nose-left-dilatation"] = 0.25 * breath_in + 0.10 * (1 + breathe) * 0.5
	w["nose-right-dilatation"] = 0.22 * breath_in + 0.10 * (1 + breathe) * 0.5
	w["nose-left-elevation"] = 0.25 * smile_l
	w["nose-right-elevation"] = 0.2 * smile_r
	w["neck-platysma"] = 0.15 * breath_in
	return w

func apply(t: float) -> void:
	var w := weights_at(t)
	for k in w:
		if _shape_index.has(k):
			head.set_blend_shape_value(_shape_index[k], clampf(w[k], 0.0, 1.4))
	var bw := blink_override if blink_override >= 0.0 else _blink(t)
	# assets_v21_blink: Blink1..Blink5 are the closed-lid poses at 0.2 .. 1.0 (the lid rolls out along an arc, a straight morph would cut through the eyeball):
	# the pose at w is the line between two neighbouring keys, so two shape weights are set
	var kpos := clampf(bw, 0.0, 1.0) * 5.0
	var k0 := mini(int(floorf(kpos)), 5)
	var kf := kpos - float(k0)
	for bm in blink_meshes:
		var mi_ := bm as MeshInstance3D
		for k in range(1, 6):
			var bi: int = mi_.find_blend_shape_by_name("Blink%d" % k)
			if bi < 0:
				continue
			var wk := 0.0
			if k == k0:
				wk = 1.0 - kf
			elif k == k0 + 1:
				wk = kf
			mi_.set_blend_shape_value(bi, wk)
	# --- eyes: gaze targets with small saccades (a few arcminutes, 3 times a second) and smooth pursuit
	var look := _gaze_at(t)
	var sac := Vector2(_hash_noise(floorf(t * 3.2), 1.0), _hash_noise(floorf(t * 3.2), 2.0)) * 0.55
	var yaw := look.x + sac.x
	var pitch := look.y + sac.y
	# blinks pull the eyes down a little; both eyes converge slightly
	pitch -= 6.0 * _blink(t) # pitch: positive = up
	eye_l.transform.basis = eye_rest_l * Basis.from_euler(Vector3(deg_to_rad(-pitch), deg_to_rad(yaw - 1.2), 0.0))
	eye_r.transform.basis = eye_rest_r * Basis.from_euler(Vector3(deg_to_rad(-pitch), deg_to_rad(yaw + 1.2), 0.0))
	# --- head: breathing, a slow drift, an attentive tilt, a small nod at the end
	var breathe := sin(t * TAU * 0.24)
	var sway := Vector3(sin(t * 0.7) * 0.6, sin(t * 0.43 + 1.0) * 0.8, sin(t * 0.31) * 0.5) # degrees: pitch, yaw, roll
	var tilt := _curve([[0, 0.0], [3.0, 2.5], [5.0, -1.0], [9.0, -2.0], [15, 0.0]], t)
	var nod := _curve([[0, 0], [12.6, 0], [13.3, 1.8], [14.2, 0.0], [15, 0.0]], t)
	var settle := _ss(4.6, 5.0, t) * (1.0 - _ss(5.0, 5.8, t)) * -1.5 # small recoil when he recognises
	var rot := Basis.from_euler(Vector3(deg_to_rad(sway.x + nod + settle), deg_to_rad(sway.y + _curve([[0, 8.0], [3.0, 8.0], [5.0, 0.0], [15, -1.0]], t)), deg_to_rad(sway.z + tilt)))
	var pivot := Vector3(0.0, 0.70, 0.0) # around the neck, in head_root's parent space
	head_root.transform = Transform3D(rot, pivot - rot * pivot + Vector3(0.0, 0.0009 * breathe, 0.0)) * head_rest
	weights_changed.emit(w)

func _gaze_at(t: float) -> Vector2:
	# degrees: x = yaw (positive = character's left), y = pitch. Eyes look left of the camera, then snap to the camera.
	var to_side := Vector2(-11.0, 1.5)
	var to_cam := Vector2(0.0, 0.0)
	var k := _ss(4.55, 4.68, t) # fast gaze shift (about 130 ms)
	var back_k := _ss(11.5, 11.7, t)
	var g := to_side.lerp(to_cam, k)
	g = g.lerp(Vector2(-3.0, -2.0), back_k * 0.5)
	return g

static func _hash_noise(a: float, b: float) -> float:
	var s := sin(a * 12.9898 + b * 78.233) * 43758.5453
	return (s - floorf(s)) * 2.0 - 1.0
