@tool
class_name FluidCollider3D
extends Node3D
## Something the liquid cannot enter: a glass, a floor, a ball, a boat. The liquid is pushed out of the shape and
## pushes back: with a RigidBody3D set as body, the body floats, is pushed by waves and sinks when it is heavy.
##
## The shape is one of the simple ones below or taken from CollisionShape3D nodes below this node (boxes, spheres,
## capsules, cylinders and planes exactly; other shapes as their bounding box). A container (glass, tank, pool)
## keeps the liquid inside instead. A drain removes the liquid that touches it.

enum Shape { FROM_CHILDREN, SPHERE, BOX, CAPSULE, CYLINDER, PLANE }
enum Role { SOLID, CONTAINER, DRAIN }

@export var shape: Shape = Shape.FROM_CHILDREN:
	set(value):
		shape = value
		update_configuration_warnings()
@export var role: Role = Role.SOLID
@export var radius := 0.5
## Total height of a capsule or cylinder.
@export var height := 1.0
@export var box_size := Vector3.ONE
## The rigid body this collider belongs to. The collider follows its motion and gives the liquid's push back to it.
@export var body: RigidBody3D
## Scales the force the liquid puts on the body (buoyancy and waves). 0 = the liquid does not push the body.
@export_range(0.0, 4.0, 0.01) var force_scale := 1.0
## The most the liquid may accelerate the body (m/s²). Stops a body from being thrown out when it is squeezed
## against a wall. A balsa block pushed under water accelerates with about 40.
@export_range(1.0, 1000.0, 1.0, "or_greater") var max_acceleration := 80.0

## Force and torque of the liquid on this collider in the last frame (N, N·m about the body's center of mass).
var fluid_force := Vector3.ZERO
var fluid_torque := Vector3.ZERO

var _last_origin := Vector3.ZERO
var _last_basis := Basis.IDENTITY
var _has_last := false
var _lin_vel := Vector3.ZERO
var _ang_vel := Vector3.ZERO


func _enter_tree() -> void:
	add_to_group(&"fluid_collider_3d")


func _exit_tree() -> void:
	remove_from_group(&"fluid_collider_3d")


func _get_configuration_warnings() -> PackedStringArray:
	var out := PackedStringArray()
	if shape == Shape.FROM_CHILDREN and find_children("*", "CollisionShape3D", true, false).is_empty():
		out.append("Add CollisionShape3D children or choose a shape.")
	return out


## Called by the volume once per physics step before the colliders are read.
func update_motion(dt: float) -> void:
	var now := global_transform
	if body != null and is_instance_valid(body):
		_lin_vel = body.linear_velocity
		_ang_vel = body.angular_velocity
	elif _has_last and dt > 0.0:
		_lin_vel = (now.origin - _last_origin) / dt
		var dq := (now.basis.get_rotation_quaternion() * _last_basis.get_rotation_quaternion().inverse()).normalized()
		var axis := dq.get_axis() if dq.get_angle() > 1e-5 else Vector3.ZERO
		_ang_vel = axis * (dq.get_angle() / dt)
	_last_origin = now.origin
	_last_basis = now.basis
	_has_last = true


func _flags() -> int:
	match role:
		Role.CONTAINER:
			return FluidSolver.FLAG_INVERTED
		Role.DRAIN:
			return FluidSolver.FLAG_DRAIN
	return 0


## The collider descriptions for the solver (each shape is one entry).
func get_descriptions() -> Array:
	var out := []
	var flags := _flags()
	if shape == Shape.FROM_CHILDREN:
		for node in find_children("*", "CollisionShape3D", true, false):
			var cs := node as CollisionShape3D
			if cs.disabled or cs.shape == null:
				continue
			var d := _from_shape(cs.shape, cs.global_transform, flags)
			if not d.is_empty():
				out.append(d)
		return out
	var t := global_transform if is_inside_tree() else transform
	var s := t.basis.get_scale()
	var b := t.basis.orthonormalized()
	match shape:
		Shape.SPHERE:
			out.append(FluidSolver.make_collider(FluidSolver.COLLIDER_SPHERE, flags, t.origin, b, radius * s.x, Vector3.ZERO, _lin_vel, _ang_vel))
		Shape.BOX:
			out.append(FluidSolver.make_collider(FluidSolver.COLLIDER_BOX, flags, t.origin, b, 0.0, box_size * s * 0.5, _lin_vel, _ang_vel))
		Shape.CAPSULE:
			var hh := maxf(height * s.y * 0.5 - radius * s.x, 0.0)
			out.append(FluidSolver.make_collider(FluidSolver.COLLIDER_CAPSULE, flags, t.origin, b, radius * s.x, Vector3(hh, 0, 0), _lin_vel, _ang_vel))
		Shape.CYLINDER:
			out.append(FluidSolver.make_collider(FluidSolver.COLLIDER_CYLINDER, flags, t.origin, b, radius * s.x, Vector3(height * s.y * 0.5, 0, 0), _lin_vel, _ang_vel))
		Shape.PLANE:
			var n := b.y
			var plane := FluidSolver.make_plane(n, n.dot(t.origin))
			plane["flags"] = flags
			out.append(plane)
	return out


func _from_shape(sh: Shape3D, t: Transform3D, flags: int) -> Dictionary:
	var s := t.basis.get_scale()
	var b := t.basis.orthonormalized()
	if sh is BoxShape3D:
		return FluidSolver.make_collider(FluidSolver.COLLIDER_BOX, flags, t.origin, b, 0.0, (sh as BoxShape3D).size * s * 0.5, _lin_vel, _ang_vel)
	if sh is SphereShape3D:
		return FluidSolver.make_collider(FluidSolver.COLLIDER_SPHERE, flags, t.origin, b, (sh as SphereShape3D).radius * s.x, Vector3.ZERO, _lin_vel, _ang_vel)
	if sh is CapsuleShape3D:
		var cap := sh as CapsuleShape3D
		return FluidSolver.make_collider(FluidSolver.COLLIDER_CAPSULE, flags, t.origin, b, cap.radius * s.x, Vector3(maxf(cap.height * s.y * 0.5 - cap.radius * s.x, 0.0), 0, 0), _lin_vel, _ang_vel)
	if sh is CylinderShape3D:
		var cyl := sh as CylinderShape3D
		return FluidSolver.make_collider(FluidSolver.COLLIDER_CYLINDER, flags, t.origin, b, cyl.radius * s.x, Vector3(cyl.height * s.y * 0.5, 0, 0), _lin_vel, _ang_vel)
	if sh is WorldBoundaryShape3D:
		var n := b * (sh as WorldBoundaryShape3D).plane.normal
		var plane := FluidSolver.make_plane(n, n.dot(t.origin) + (sh as WorldBoundaryShape3D).plane.d)
		plane["flags"] = flags
		return plane
	# Any other shape: its bounding box (a box is a rough stand-in; use boxes or spheres for exact results).
	var aabb := sh.get_debug_mesh().get_aabb()
	return FluidSolver.make_collider(FluidSolver.COLLIDER_BOX, flags, t * aabb.get_center(), b, 0.0, aabb.size * s * 0.5, _lin_vel, _ang_vel)


## Center of mass of the body in world space (the point the torque refers to).
func body_center() -> Vector3:
	if body != null and is_instance_valid(body):
		return body.global_transform * body.center_of_mass if body.center_of_mass_mode == RigidBody3D.CENTER_OF_MASS_MODE_CUSTOM else body.global_position
	return global_position


## Gives the force the liquid put on this collider to the body.
func apply_fluid_force(force: Vector3, torque: Vector3) -> void:
	fluid_force = force
	fluid_torque = torque
	if body != null and is_instance_valid(body) and force_scale > 0.0 and not body.sleeping:
		var cap := max_acceleration * body.mass
		var length := force.length()
		var k := 1.0 if length <= cap else cap / length
		body.apply_central_force(force * (k * force_scale))
		body.apply_torque(torque * (k * force_scale))
