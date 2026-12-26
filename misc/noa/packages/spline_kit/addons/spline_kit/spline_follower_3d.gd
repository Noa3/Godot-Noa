@tool
class_name SplineFollower3D
extends Node3D
## Moves a node along a [Path3D] at a given speed in meters per second, the way a vehicle on a road, a train on a track
## or a camera on a rail moves. The distance is real meters (the curve is sampled by arc length), so the speed is even
## on any curve. Unlike a plain [PathFollow3D] it also gives speed ramps, a speed curve along the path, end behaviors
## with signals, a look-ahead for smooth turning, jumping to the point nearest to a position, and it keeps going when
## the curve grows at the end (see [method SplinePath3D.append_point]).
##
## Put it anywhere (it moves itself, or the node in [member target]) and set [member path].

signal reached_end
signal reached_start
signal looped

enum LoopMode {
	STOP,
	LOOP,
	PING_PONG,
}

enum Rotation {
	NONE,
	FOLLOW,
	FOLLOW_LEVEL,
}

## The path to follow. Leave empty to use the parent when it is a [Path3D].
@export var path: NodePath:
	set(value):
		path = value
		_connect_path()
## The node that is moved. Empty moves this node itself.
@export var target: NodePath
## Optional: a [SplineMesh3D] (a road) to drive on. Position and tilt then come from the road surface, including the
## ground it lies on, instead of from the bare curve.
@export var surface: NodePath
## Speed along the curve in meters per second. Negative goes backwards.
@export_range(-1000.0, 1000.0, 0.01, "or_greater", "or_less", "suffix:m/s") var speed := 5.0
## How fast the real speed approaches [member speed] (m/s²). 0 jumps to it at once.
@export_range(0.0, 1000.0, 0.01, "or_greater", "suffix:m/s²") var acceleration := 0.0
## Speed multiplier along the path: x is the progress from 0 to 1, y the factor. Leave empty for 1 everywhere.
@export var speed_curve: Curve
@export var loop_mode := LoopMode.STOP
## Starts moving when the scene starts. Otherwise call [method play].
@export var autoplay := true
## At the end of a [constant LoopMode.STOP] path: stay put and keep playing, so that the node moves on by itself when
## the curve grows (a road that is built while the vehicle drives, a snake that gets longer). [signal reached_end]
## is still sent once.
@export var wait_for_growth := false
@export_group("Placement")
## Where on the curve, in meters from the start.
@export_range(0.0, 100000.0, 0.01, "or_greater", "suffix:m") var distance := 0.0:
	set(value):
		distance = maxf(value, 0.0)
		if is_inside_tree():
			_apply()
## Sideways shift (positive = right of the direction of travel) and height above the curve.
@export var lateral_offset := 0.0
@export var height_offset := 0.0
@export var rotation_mode := Rotation.FOLLOW
## Looks this far ahead along the curve for the direction, which smooths out sharp bends. 0 uses the local direction.
@export_range(0.0, 100.0, 0.1, "or_greater", "suffix:m") var look_ahead := 0.0
## How quickly the rotation follows (turns per second, 0 = at once).
@export_range(0.0, 60.0, 0.1) var rotation_smoothing := 0.0
@export var physics_process_callback := false:
	set(value):
		physics_process_callback = value
		_update_processing()

var _playing := false
var _direction := 1.0
var _current_speed := 0.0
var _path_node: Path3D
var _end_signalled := false
var _smooth_next := false


func _ready() -> void:
	_connect_path()
	_playing = autoplay and not Engine.is_editor_hint()
	_current_speed = speed if acceleration <= 0.0 else 0.0
	_update_processing()
	_apply()


func _update_processing() -> void:
	set_process(not physics_process_callback)
	set_physics_process(physics_process_callback)


func _process(delta: float) -> void:
	if _playing:
		advance(delta)


func _physics_process(delta: float) -> void:
	if _playing:
		advance(delta)


func play() -> void:
	_playing = true
	_end_signalled = false


func pause() -> void:
	_playing = false


func is_playing() -> bool:
	return _playing


## The real speed at the moment (after the ramp and the speed curve), in m/s along the curve.
func get_current_speed() -> float:
	return _current_speed


func get_path_node() -> Path3D:
	if _path_node != null and is_instance_valid(_path_node):
		return _path_node
	_connect_path()
	return _path_node


func _connect_path() -> void:
	_path_node = null
	if not is_inside_tree():
		return
	var node: Node = get_node_or_null(path) if not path.is_empty() else get_parent()
	if node is Path3D:
		_path_node = node


func get_curve_length() -> float:
	var p := get_path_node()
	return p.curve.get_baked_length() if p != null and p.curve != null else 0.0


## 0 at the start, 1 at the end of the curve.
func get_progress() -> float:
	var length := get_curve_length()
	return clampf(distance / length, 0.0, 1.0) if length > 0.0 else 0.0


func set_progress(value: float) -> void:
	distance = clampf(value, 0.0, 1.0) * get_curve_length()


func get_remaining() -> float:
	return maxf(get_curve_length() - distance, 0.0)


## The distance along the curve of the point nearest to [param world_position].
func get_nearest_distance(world_position: Vector3) -> float:
	var p := get_path_node()
	if p == null or p.curve == null:
		return 0.0
	return p.curve.get_closest_offset(p.global_transform.affine_inverse() * world_position)


## Jumps to the point of the curve nearest to [param world_position].
func snap_to_nearest(world_position: Vector3) -> void:
	distance = get_nearest_distance(world_position)


## Moves on by [param delta] seconds (this is what runs every frame while playing).
func advance(delta: float) -> void:
	var length := get_curve_length()
	if length <= 0.0:
		return
	var wanted := speed * _direction
	if speed_curve != null:
		wanted *= speed_curve.sample_baked(clampf(distance / length, 0.0, 1.0))
	if acceleration > 0.0:
		_current_speed = move_toward(_current_speed, wanted, acceleration * delta)
	else:
		_current_speed = wanted
	# _current_speed already includes the direction when ping-pong turned it round.
	var step := _current_speed * delta
	var new_distance := distance + step
	if new_distance > length:
		match loop_mode:
			LoopMode.STOP:
				new_distance = length
				if not _end_signalled and step > 0.0:
					_end_signalled = true
					if not wait_for_growth:
						_playing = false
					distance = new_distance
					_apply()
					reached_end.emit()
					return
			LoopMode.LOOP:
				new_distance = fposmod(new_distance, length)
				looped.emit()
			LoopMode.PING_PONG:
				new_distance = length - (new_distance - length)
				_direction = -_direction
				_current_speed = -_current_speed
				reached_end.emit()
	elif new_distance < 0.0:
		match loop_mode:
			LoopMode.STOP:
				new_distance = 0.0
				if step < 0.0:
					_playing = false
					distance = 0.0
					_apply()
					reached_start.emit()
					return
			LoopMode.LOOP:
				new_distance = fposmod(new_distance, length)
				looped.emit()
			LoopMode.PING_PONG:
				new_distance = -new_distance
				_direction = -_direction
				_current_speed = -_current_speed
				reached_start.emit()
	else:
		_end_signalled = false
	_smooth_next = true
	distance = new_distance
	_smooth_next = false


## The transform (world space) of the curve at [param at_distance], with the offsets applied.
func get_frame_at(at_distance: float) -> Transform3D:
	var p := get_path_node()
	if p == null or p.curve == null or p.curve.get_baked_length() <= 0.0:
		return global_transform
	var curve := p.curve
	var length := curve.get_baked_length()
	var o := clampf(at_distance, 0.0, maxf(length - 0.0005, 0.0))
	var road := get_node_or_null(surface) as SplineMesh3D if not surface.is_empty() else null
	var frame: Transform3D
	var to_world: Transform3D
	if road != null:
		frame = road.sample_frame(o)
		to_world = road.global_transform
	else:
		frame = curve.sample_baked_with_rotation(o, true, true)
		to_world = p.global_transform
	var basis := frame.basis.orthonormalized()
	if look_ahead > 0.0:
		var ahead_frame := road.sample_frame(clampf(o + look_ahead, 0.0, length)) if road != null else curve.sample_baked_with_rotation(clampf(o + look_ahead, 0.0, length), true, true)
		var direction := ahead_frame.origin - frame.origin
		if direction.length_squared() > 1e-8:
			basis = _basis_looking(direction.normalized(), basis.y)
	var position := frame.origin + basis.x * lateral_offset + basis.y * height_offset
	return to_world * Transform3D(basis, position)


func _basis_looking(forward: Vector3, up_hint: Vector3) -> Basis:
	var right := forward.cross(up_hint).normalized()
	if right.length_squared() < 1e-8:
		right = forward.cross(Vector3.UP).normalized()
	var up := right.cross(forward).normalized()
	return Basis(right, up, -forward)


func _apply() -> void:
	var node: Node3D = self
	if not target.is_empty():
		node = get_node_or_null(target) as Node3D
		if node == null:
			return
	if get_path_node() == null:
		return
	var frame := get_frame_at(distance)
	var result := node.global_transform
	result.origin = frame.origin
	if rotation_mode != Rotation.NONE:
		var wanted := frame.basis.orthonormalized()
		if rotation_mode == Rotation.FOLLOW_LEVEL:
			var forward := -wanted.z
			forward.y = 0.0
			if forward.length_squared() > 1e-8:
				wanted = _basis_looking(forward.normalized(), Vector3.UP)
		var current := node.global_transform.basis.orthonormalized()
		if rotation_smoothing > 0.0 and _smooth_next and is_inside_tree():
			var weight := 1.0 - exp(-rotation_smoothing * get_process_delta_time())
			wanted = current.slerp(wanted, clampf(weight, 0.0, 1.0))
		result.basis = wanted.scaled(node.global_transform.basis.get_scale())
	node.global_transform = result


func _enter_tree() -> void:
	_connect_path()
