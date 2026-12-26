@tool
class_name FluidEmitter2D
extends Node2D
## Makes liquid in 2D. Put it below a FluidVolume2D. A jet pours along the emitter's local +X axis (rotate the node to
## aim it); a rectangle or circle fills its shape once or keeps producing particles inside it.

enum Shape { JET, RECTANGLE, CIRCLE }

@export var enabled := true
@export var shape: Shape = Shape.JET
@export_range(0.0, 20000.0, 1.0, "or_greater") var rate := 120.0
## Speed of the jet in pixels per second.
@export_range(0.0, 5000.0, 1.0, "or_greater") var speed := 300.0
@export_range(0.0, 45.0, 0.5) var spread_degrees := 3.0
## Width of the nozzle, or radius of the circle, in pixels.
@export_range(1.0, 2000.0, 0.5, "or_greater") var radius := 8.0
@export var rect_size := Vector2(160.0, 100.0)
@export var fill_on_ready := true

var _carry := 0.0
var _rng := RandomNumberGenerator.new()


func _ready() -> void:
	_rng.seed = hash(get_path())


func produce(dt: float, _spacing: float) -> Array:
	var pos := PackedVector3Array()
	var vel := PackedVector3Array()
	if not enabled:
		return [pos, vel]
	if shape == Shape.JET:
		_carry += rate * dt
		var n := int(_carry)
		_carry -= n
		var forward := global_transform.x.normalized()
		var side := global_transform.y.normalized()
		for i in n:
			var jitter := side * _rng.randf_range(-radius, radius)
			var dir := forward.rotated(deg_to_rad(_rng.randfn(0.0, spread_degrees * 0.5)))
			var t := (float(i) + _rng.randf()) / maxf(n, 1.0) * dt
			var p := global_position + jitter + forward * speed * t
			pos.append(Vector3(p.x, p.y, 0.0))
			vel.append(Vector3(dir.x, dir.y, 0.0) * speed)
	elif not fill_on_ready:
		_carry += rate * dt
		var n2 := int(_carry)
		_carry -= n2
		for i in n2:
			var q := _random_inside()
			pos.append(Vector3(q.x, q.y, 0.0))
			vel.append(Vector3.ZERO)
	return [pos, vel]


func fill_points(spacing: float) -> PackedVector3Array:
	var out := PackedVector3Array()
	var half := rect_size * 0.5 if shape == Shape.RECTANGLE else Vector2.ONE * radius
	var count := Vector2i((half * 2.0 / spacing).ceil())
	for y in count.y:
		for x in count.x:
			var local := Vector2(-half.x + (x + 0.5) * spacing, -half.y + (y + 0.5) * spacing)
			if shape == Shape.CIRCLE and local.length() > radius:
				continue
			var w := global_transform * local
			out.append(Vector3(w.x, w.y, 0.0))
	return out


func _random_inside() -> Vector2:
	if shape == Shape.RECTANGLE:
		var h := rect_size * 0.5
		return global_transform * Vector2(_rng.randf_range(-h.x, h.x), _rng.randf_range(-h.y, h.y))
	return global_position + Vector2.from_angle(_rng.randf() * TAU) * radius * sqrt(_rng.randf())
