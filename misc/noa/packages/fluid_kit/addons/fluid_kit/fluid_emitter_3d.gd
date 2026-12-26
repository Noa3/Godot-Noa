@tool
class_name FluidEmitter3D
extends Node3D
## Makes liquid. Put it below a FluidVolume3D. A jet pours along the emitter's -Z axis (like a camera looks) with
## the given speed; a box or sphere fills its shape once (a full glass, a dam) or keeps producing particles inside it.

enum Shape { JET, BOX, SPHERE }

@export var enabled := true
@export var shape: Shape = Shape.JET
## Particles per second while enabled (a continuous stream).
@export_range(0.0, 20000.0, 1.0, "or_greater") var rate := 600.0
## Speed of the jet in m/s.
@export_range(0.0, 50.0, 0.05, "or_greater") var speed := 2.0
## Opening angle of the jet.
@export_range(0.0, 45.0, 0.5) var spread_degrees := 3.0
## Radius of the jet's nozzle, or of the sphere.
@export_range(0.001, 10.0, 0.001, "or_greater") var radius := 0.03
@export var box_size := Vector3(0.5, 0.5, 0.5)
## For a box or sphere: fill the whole shape once when the scene starts and then stop.
@export var fill_on_ready := true

var _carry := 0.0
var _rng := RandomNumberGenerator.new()


func _ready() -> void:
	_rng.seed = hash(get_path())


## The particles for this step, as [positions, velocities].
func produce(dt: float, spacing: float) -> Array:
	var pos := PackedVector3Array()
	var vel := PackedVector3Array()
	if not enabled:
		return [pos, vel]
	if shape == Shape.JET:
		_carry += rate * dt
		var n := int(_carry)
		_carry -= n
		var forward := -global_basis.z.normalized()
		var side := global_basis.x.normalized()
		var up := global_basis.y.normalized()
		for i in n:
			var a := _rng.randf() * TAU
			var rr := radius * sqrt(_rng.randf())
			var jitter := (side * cos(a) + up * sin(a)) * rr
			var dir := forward.rotated(side, deg_to_rad(_rng.randfn(0.0, spread_degrees * 0.5))).rotated(up, deg_to_rad(_rng.randfn(0.0, spread_degrees * 0.5)))
			# Spread the particles of one step along the way they travel, so the stream is even.
			var t := (float(i) + _rng.randf()) / maxf(n, 1.0) * dt
			pos.append(global_position + jitter + forward * speed * t)
			vel.append(dir * speed)
	elif not fill_on_ready:
		_carry += rate * dt
		var n2 := int(_carry)
		_carry -= n2
		for i in n2:
			pos.append(_random_inside())
			vel.append(global_basis * Vector3(0.0, 0.0, -speed))
	return [pos, vel]


## All lattice points inside the shape (used once for a fill).
func fill_points(spacing: float) -> PackedVector3Array:
	var out := PackedVector3Array()
	var half := box_size * 0.5 if shape == Shape.BOX else Vector3.ONE * radius
	var count := Vector3i((half * 2.0 / spacing).ceil())
	for z in count.z:
		for y in count.y:
			for x in count.x:
				var local := Vector3(-half.x + (x + 0.5) * spacing, -half.y + (y + 0.5) * spacing, -half.z + (z + 0.5) * spacing)
				if shape == Shape.SPHERE and local.length() > radius:
					continue
				out.append(global_transform * local)
	return out


func _random_inside() -> Vector3:
	if shape == Shape.BOX:
		var h := box_size * 0.5
		return global_transform * Vector3(_rng.randf_range(-h.x, h.x), _rng.randf_range(-h.y, h.y), _rng.randf_range(-h.z, h.z))
	var v := Vector3(_rng.randfn(), _rng.randfn(), _rng.randfn()).normalized() * radius * pow(_rng.randf(), 1.0 / 3.0)
	return global_position + v
