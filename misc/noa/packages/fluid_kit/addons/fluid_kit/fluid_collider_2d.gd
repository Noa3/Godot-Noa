@tool
class_name FluidCollider2D
extends Node2D
## 2D counterpart of FluidCollider3D: a wall, a floor, a ball or a boat the liquid cannot enter. Shapes come from the
## simple ones below or from CollisionShape2D children (rectangles, circles, capsules and lines exactly, polygons as
## their bounding rectangle). Sizes are in pixels. A RigidBody2D set as body floats and is pushed by the liquid.

enum Shape { FROM_CHILDREN, CIRCLE, RECTANGLE, CAPSULE, PLANE }
enum Role { SOLID, CONTAINER, DRAIN }

@export var shape: Shape = Shape.FROM_CHILDREN
@export var role: Role = Role.SOLID
@export var radius := 32.0
@export var height := 96.0
@export var rect_size := Vector2(64.0, 64.0)
@export var body: RigidBody2D
@export_range(0.0, 4.0, 0.01) var force_scale := 1.0
@export_range(1.0, 100000.0, 1.0, "or_greater") var max_acceleration := 6000.0

var fluid_force := Vector2.ZERO
var fluid_torque := 0.0

const DEPTH := 100000.0

var _last_origin := Vector2.ZERO
var _last_rotation := 0.0
var _has_last := false
var _lin_vel := Vector2.ZERO
var _ang_vel := 0.0


func _enter_tree() -> void:
	add_to_group(&"fluid_collider_2d")


func _exit_tree() -> void:
	remove_from_group(&"fluid_collider_2d")


func update_motion(dt: float) -> void:
	if body != null and is_instance_valid(body):
		_lin_vel = body.linear_velocity
		_ang_vel = body.angular_velocity
	elif _has_last and dt > 0.0:
		_lin_vel = (global_position - _last_origin) / dt
		_ang_vel = angle_difference(_last_rotation, global_rotation) / dt
	_last_origin = global_position
	_last_rotation = global_rotation
	_has_last = true


func _flags() -> int:
	match role:
		Role.CONTAINER:
			return FluidSolver.FLAG_INVERTED
		Role.DRAIN:
			return FluidSolver.FLAG_DRAIN
	return 0


static func _basis_of(t: Transform2D) -> Basis:
	return Basis(Vector3(t.x.x, t.x.y, 0.0).normalized(), Vector3(t.y.x, t.y.y, 0.0).normalized(), Vector3(0.0, 0.0, 1.0))


func get_descriptions() -> Array:
	var out := []
	var flags := _flags()
	var lv := Vector3(_lin_vel.x, _lin_vel.y, 0.0)
	var av := Vector3(0.0, 0.0, _ang_vel)
	if shape == Shape.FROM_CHILDREN:
		for node in find_children("*", "CollisionShape2D", true, false):
			var cs := node as CollisionShape2D
			if cs.disabled or cs.shape == null:
				continue
			var d := _from_shape(cs.shape, cs.global_transform, flags, lv, av)
			if not d.is_empty():
				out.append(d)
		return out
	var t := global_transform
	var s := t.get_scale()
	var b := _basis_of(t)
	var c := Vector3(t.origin.x, t.origin.y, 0.0)
	match shape:
		Shape.CIRCLE:
			out.append(FluidSolver.make_collider(FluidSolver.COLLIDER_SPHERE, flags, c, b, radius * s.x, Vector3.ZERO, lv, av))
		Shape.RECTANGLE:
			out.append(FluidSolver.make_collider(FluidSolver.COLLIDER_BOX, flags, c, b, 0.0, Vector3(rect_size.x * s.x * 0.5, rect_size.y * s.y * 0.5, DEPTH), lv, av))
		Shape.CAPSULE:
			out.append(FluidSolver.make_collider(FluidSolver.COLLIDER_CAPSULE, flags, c, b, radius * s.x, Vector3(maxf(height * s.y * 0.5 - radius * s.x, 0.0), 0, 0), lv, av))
		Shape.PLANE:
			# The free side is up (local -Y): the ground is the half plane below the node.
			var n := -Vector3(t.y.x, t.y.y, 0.0).normalized()
			var plane := FluidSolver.make_plane(n, n.dot(c))
			plane["flags"] = flags
			out.append(plane)
	return out


func _from_shape(sh: Shape2D, t: Transform2D, flags: int, lv: Vector3, av: Vector3) -> Dictionary:
	var s := t.get_scale()
	var b := _basis_of(t)
	var c := Vector3(t.origin.x, t.origin.y, 0.0)
	if sh is RectangleShape2D:
		var sz := (sh as RectangleShape2D).size
		return FluidSolver.make_collider(FluidSolver.COLLIDER_BOX, flags, c, b, 0.0, Vector3(sz.x * s.x * 0.5, sz.y * s.y * 0.5, DEPTH), lv, av)
	if sh is CircleShape2D:
		return FluidSolver.make_collider(FluidSolver.COLLIDER_SPHERE, flags, c, b, (sh as CircleShape2D).radius * s.x, Vector3.ZERO, lv, av)
	if sh is CapsuleShape2D:
		var cap := sh as CapsuleShape2D
		return FluidSolver.make_collider(FluidSolver.COLLIDER_CAPSULE, flags, c, b, cap.radius * s.x, Vector3(maxf(cap.height * s.y * 0.5 - cap.radius * s.x, 0.0), 0, 0), lv, av)
	if sh is WorldBoundaryShape2D:
		var wb := sh as WorldBoundaryShape2D
		var n2 := t.basis_xform(wb.normal).normalized()
		var n := Vector3(n2.x, n2.y, 0.0)
		var origin := t * (wb.normal * wb.distance)
		var plane := FluidSolver.make_plane(n, n.dot(Vector3(origin.x, origin.y, 0.0)))
		plane["flags"] = flags
		return plane
	var r := sh.get_rect()
	var center := t * r.get_center()
	return FluidSolver.make_collider(FluidSolver.COLLIDER_BOX, flags, Vector3(center.x, center.y, 0.0), b, 0.0, Vector3(r.size.x * s.x * 0.5, r.size.y * s.y * 0.5, DEPTH), lv, av)


func body_center() -> Vector2:
	if body != null and is_instance_valid(body):
		if body.center_of_mass_mode == RigidBody2D.CENTER_OF_MASS_MODE_CUSTOM:
			return body.global_transform * body.center_of_mass
		return body.global_position
	return global_position


func apply_fluid_force(force: Vector2, torque: float) -> void:
	fluid_force = force
	fluid_torque = torque
	if body != null and is_instance_valid(body) and force_scale > 0.0 and not body.sleeping:
		var cap := max_acceleration * body.mass
		var length := force.length()
		var k := 1.0 if length <= cap else cap / length
		body.apply_central_force(force * (k * force_scale))
		body.apply_torque(torque * (k * force_scale))
