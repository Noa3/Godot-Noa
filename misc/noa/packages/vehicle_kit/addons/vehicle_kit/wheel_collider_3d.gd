class_name WheelCollider3D
extends Node3D
## A wheel with suspension and tyre friction, like Unity's WheelCollider.
##
## Put one wheel node at each wheel mount as a child of the vehicle's [RigidBody3D]. The node's origin is the
## top of the suspension; the wheel hangs below it along the node's local Y axis, up to
## [member suspension_distance], and the wheel's forward direction is the node's -Z axis. Every physics frame
## the wheel casts a ray down, pushes the body up with a spring and damper, and pushes it along the ground with
## forces taken from the [member forward_friction] and [member sideways_friction] curves.
##
## Drive it from a script: set [member motor_torque], [member brake_torque] and [member steer_angle] each frame.
## [method get_ground_hit] and [method get_world_pose] give what you need for sound, tyre tracks and the
## visible wheel.

## Emitted when the wheel touches the ground after being in the air.
signal landed
## Emitted when the wheel leaves the ground.
signal lifted

## Mass of the wheel in kg. Together with [member radius] it sets how quickly the wheel spins up.
@export_range(0.1, 1000.0, 0.1, "or_greater") var mass := 20.0
## Radius of the wheel in meters.
@export_range(0.01, 5.0, 0.01, "or_greater") var radius := 0.5
## Resistance to the wheel's spin in N·m per rad/s.
@export_range(0.0, 100.0, 0.01, "or_greater") var wheel_damping_rate := 0.25
## How far the wheel can extend below the node, in meters.
@export_range(0.01, 5.0, 0.01, "or_greater") var suspension_distance := 0.3
## Spring stiffness in N/m.
@export_range(0.0, 1000000.0, 100.0, "or_greater") var suspension_spring := 35000.0
## Damper strength in N·s/m.
@export_range(0.0, 100000.0, 10.0, "or_greater") var suspension_damper := 4500.0
## Where the suspension rests without load: 0 is fully compressed, 1 is fully extended.
@export_range(0.0, 1.0, 0.01) var suspension_target_position := 0.5
## Grip along the direction the wheel rolls.
@export var forward_friction: WheelFrictionCurve = WheelFrictionCurve.make_forward()
## Grip across the direction the wheel rolls.
@export var sideways_friction: WheelFrictionCurve = WheelFrictionCurve.make_sideways()
## The collision layers the wheel's ray looks for.
@export_flags_3d_physics var collision_mask := 1
## A node (usually a [MeshInstance3D]) that is moved and turned to match the wheel every frame.
@export var wheel_visual: Node3D
## A vehicle that rests would fall asleep, and a sleeping body does not feel the wheels. When this is on the
## wheel keeps the body from sleeping.
@export var keep_body_awake := true

## Torque in N·m that drives the wheel. Set it every frame, for example from the throttle.
var motor_torque := 0.0
## Braking torque in N·m, always opposing the wheel's spin.
var brake_torque := 0.0
## Steering angle in degrees. Positive turns the wheel to the right, as in Unity.
var steer_angle := 0.0

## The speed below which slip is divided by this speed instead of the real one, in m/s. A higher value gives
## a softer grip at a standstill.
const MIN_SLIP_SPEED := 0.5

var _body: RigidBody3D
var _query := PhysicsRayQueryParameters3D.new()
var _spin_speed := 0.0 # rad/s, positive when the wheel rolls forward.
var _spin_angle := 0.0
var _extension := 0.0 # How far the wheel hangs below the node, 0 to suspension_distance.
var _compression_speed := 0.0
var _grounded := false
var _hit := {}
var _force := 0.0
var _forward_slip := 0.0
var _sideways_slip := 0.0
var _contact_point := Vector3.ZERO
var _contact_normal := Vector3.UP


func _ready() -> void:
	_extension = suspension_distance * suspension_target_position
	var node := get_parent()
	while node and not node is RigidBody3D:
		node = node.get_parent()
	_body = node as RigidBody3D
	if _body == null:
		push_warning("WheelCollider3D '%s' needs a RigidBody3D as one of its parents." % name)
		set_physics_process(false)
		return
	if keep_body_awake:
		_body.can_sleep = false
	_query.exclude = [_body.get_rid()]
	_query.hit_from_inside = false


## True if the wheel's ray hits the ground.
func is_grounded() -> bool:
	return _grounded


## The wheel's rotation speed in revolutions per minute (positive when it rolls forward).
func get_rpm() -> float:
	return _spin_speed * 60.0 / TAU


## Sets the rotation speed of the wheel in revolutions per minute, for example to start a vehicle that is
## already moving.
func set_rpm(rpm: float) -> void:
	_spin_speed = rpm * TAU / 60.0


## The slip along the rolling direction: 0 when the wheel rolls freely, positive while it spins faster than
## the ground passes (wheel spin), negative while it is slower (braking, locked wheel). Between -1 and 1.
func get_forward_slip() -> float:
	return _forward_slip


## The slip across the rolling direction: the tangent of the angle between the wheel's direction and its
## movement over the ground. 0 when the wheel does not slide sideways.
func get_sideways_slip() -> float:
	return _sideways_slip


## Where the wheel touches the ground, in global coordinates. Only meaningful while [method is_grounded].
func get_contact_point() -> Vector3:
	return _contact_point


## The force in newtons that the suspension pushes the body up with.
func get_suspension_force() -> float:
	return _force


## What the wheel touches, in the fields of Unity's WheelHit: [code]collider[/code], [code]point[/code],
## [code]normal[/code], [code]forward_dir[/code], [code]sideways_dir[/code], [code]force[/code] (the load on the
## wheel in N), [code]forward_slip[/code] and [code]sideways_slip[/code]. Empty while the wheel is in the air.
func get_ground_hit() -> Dictionary:
	return _hit


## The pose of the visible wheel in global coordinates: at the end of the suspension, steered and turned by
## the spin.
func get_world_pose() -> Transform3D:
	var base := global_transform
	var steer := Basis(Vector3.UP, deg_to_rad(-steer_angle))
	var spin := Basis(Vector3.RIGHT, -_spin_angle)
	base.basis = (base.basis.orthonormalized() * steer * spin)
	base.origin = global_transform * Vector3(0, -_extension, 0)
	return base


func _process(_delta: float) -> void:
	if wheel_visual and is_inside_tree():
		var pose := get_world_pose()
		pose.basis = pose.basis.scaled_local(wheel_visual.global_basis.get_scale())
		wheel_visual.global_transform = pose


func _physics_process(delta: float) -> void:
	if _body == null or delta <= 0.0:
		return
	var origin := global_transform.origin
	var up := global_basis.y.normalized()
	var down := -up

	# Ray from the suspension origin down to the lowest the wheel can reach.
	_query.from = origin
	_query.to = origin + down * (suspension_distance + radius)
	_query.collision_mask = collision_mask
	var result := get_world_3d().direct_space_state.intersect_ray(_query)

	var gravity := _gravity_length()
	var was_grounded := _grounded
	var hit_extension := suspension_distance
	var bump := 0.0 # How far the ground reaches past the fully compressed suspension.
	_grounded = not result.is_empty()
	if _grounded:
		var ray_length := origin.distance_to(result.position)
		hit_extension = ray_length - radius
		if hit_extension < 0.0:
			bump = -hit_extension
			hit_extension = 0.0
		_contact_point = result.position
		_contact_normal = result.normal

	# Suspension: spring toward the rest position, damper against the speed. The wheel hangs at
	# _extension; a shorter hit distance compresses it.
	var previous_extension := _extension
	_extension = minf(hit_extension, suspension_distance)
	_compression_speed = -(_extension - previous_extension) / delta
	var load := 0.0
	var contact_velocity := Vector3.ZERO
	if _grounded:
		var rest_extension := suspension_distance * suspension_target_position
		var compression := rest_extension - _extension + bump
		load = maxf(suspension_spring * compression + suspension_damper * _compression_speed, 0.0)
		var hub := origin + down * _extension
		_force = load
		var body_center := _body.to_global(_body.center_of_mass)
		var ground_body := result.collider as RigidBody3D
		var ground_velocity := Vector3.ZERO
		if ground_body:
			var ground_center := ground_body.to_global(ground_body.center_of_mass)
			ground_velocity = ground_body.linear_velocity + ground_body.angular_velocity.cross(_contact_point - ground_center)
		contact_velocity = _body.linear_velocity + _body.angular_velocity.cross(_contact_point - body_center) - ground_velocity

		# Directions on the ground plane.
		var steer_basis := global_basis.orthonormalized() * Basis(Vector3.UP, deg_to_rad(-steer_angle))
		var forward := (-steer_basis.z - _contact_normal * (-steer_basis.z).dot(_contact_normal)).normalized()
		var sideways := forward.cross(_contact_normal).normalized()
		var vx := contact_velocity.dot(forward)
		var vy := contact_velocity.dot(sideways)

		# Spin: motor and brake first, then the tyre force acts on the new speed.
		var inertia := 0.5 * mass * radius * radius
		_spin_speed += motor_torque / inertia * delta
		_spin_speed -= wheel_damping_rate * _spin_speed / inertia * delta
		_spin_speed = _apply_brake(_spin_speed, inertia, delta)
		var surface_speed := _spin_speed * radius

		# Slip.
		var denominator := maxf(maxf(absf(vx), absf(surface_speed)), MIN_SLIP_SPEED)
		_forward_slip = clampf((surface_speed - vx) / denominator, -1.0, 1.0)
		_sideways_slip = clampf(vy / maxf(absf(vx), MIN_SLIP_SPEED), -10.0, 10.0)

		var fx := load * forward_friction.evaluate(_forward_slip) * signf(_forward_slip)
		var fy := -load * sideways_friction.evaluate(_sideways_slip) * signf(_sideways_slip)
		# The friction circle: both together cannot exceed the best grip of the two curves.
		var limit := load * maxf(forward_friction.max_value(), sideways_friction.max_value())
		var combined := sqrt(fx * fx + fy * fy)
		if combined > limit and combined > 0.0:
			var scale := limit / combined
			fx *= scale
			fy *= scale
		# A force must not push the wheel or the body past the speed that removes the slip within one step.
		# A wheel that the brake holds does not give way, so only the body counts then.
		var body_share := maxf(load / maxf(gravity, 0.001), 0.01)
		var held := brake_torque >= absf(fx) * radius
		var effective_mass := body_share if held else 1.0 / (radius * radius / inertia + 1.0 / body_share)
		var fx_limit := effective_mass * absf(surface_speed - vx) / delta
		fx = clampf(fx, -fx_limit, fx_limit)
		var fy_limit := body_share * absf(vy) / delta
		fy = clampf(fy, -fy_limit, fy_limit)

		# Reaction of the tyre on the spin; a brake takes up what it can.
		_spin_speed -= fx * radius / inertia * delta
		_spin_speed = _apply_brake(_spin_speed, inertia, delta)

		var force := up * load + forward * fx + sideways * fy
		_body.apply_force(force, hub - _body.global_position)
		if ground_body:
			ground_body.apply_force(-force, _contact_point - ground_body.global_position)

		_hit = {
			"collider": result.collider,
			"point": _contact_point,
			"normal": _contact_normal,
			"forward_dir": forward,
			"sideways_dir": sideways,
			"force": load,
			"forward_slip": _forward_slip,
			"sideways_slip": _sideways_slip,
		}
	else:
		# In the air the wheel keeps spinning, driven and braked, and hangs at its full extension.
		_force = 0.0
		var inertia := 0.5 * mass * radius * radius
		_spin_speed += motor_torque / inertia * delta
		_spin_speed -= wheel_damping_rate * _spin_speed / inertia * delta
		_spin_speed = _apply_brake(_spin_speed, inertia, delta)
		_forward_slip = 0.0
		_sideways_slip = 0.0
		_hit = {}
		_compression_speed = 0.0

	_spin_angle = fposmod(_spin_angle + _spin_speed * delta, TAU)

	if _grounded and not was_grounded:
		landed.emit()
	elif was_grounded and not _grounded:
		lifted.emit()


func _apply_brake(speed: float, inertia: float, delta: float) -> float:
	if brake_torque <= 0.0:
		return speed
	var change := brake_torque / inertia * delta
	if absf(speed) <= change:
		return 0.0
	return speed - signf(speed) * change


func _gravity_length() -> float:
	return absf(float(ProjectSettings.get_setting("physics/3d/default_gravity", 9.8))) * (_body.gravity_scale if _body else 1.0)
