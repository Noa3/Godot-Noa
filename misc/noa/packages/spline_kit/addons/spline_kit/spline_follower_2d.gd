@tool
class_name SplineFollower2D
extends Node2D
## The 2D version of [SplineFollower3D]: moves a node along a [Path2D] at a speed in pixels per second (the curve is
## measured by arc length, so the speed is even on any bend), with an acceleration ramp, a speed curve along the path,
## end behaviors with signals, look-ahead for smooth turning, the point nearest to a position, and it keeps going when
## the curve grows at the end (see [method SplinePath2D.append_point]).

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
}

## The path to follow. Leave empty to use the parent when it is a [Path2D].
@export var path: NodePath:
	set(value):
		path = value
		_connect_path()
## The node that is moved. Empty moves this node itself.
@export var target: NodePath
@export_range(-10000.0, 10000.0, 0.1, "or_greater", "or_less", "suffix:px/s") var speed := 120.0
@export_range(0.0, 10000.0, 0.1, "or_greater", "suffix:px/s²") var acceleration := 0.0
## Speed multiplier along the path: x is the progress from 0 to 1, y the factor.
@export var speed_curve: Curve
@export var loop_mode := LoopMode.STOP
@export var autoplay := true
## At the end of a stopping path: stay put and keep playing, so that the node moves on when the curve grows.
@export var wait_for_growth := false
@export_group("Placement")
@export_range(0.0, 1000000.0, 0.1, "or_greater", "suffix:px") var distance := 0.0:
	set(value):
		distance = maxf(value, 0.0)
		if is_inside_tree():
			_apply()
## Sideways shift (positive = right of the direction of travel, which is down on the screen when travelling to the right).
@export var lateral_offset := 0.0
@export var rotation_mode := Rotation.FOLLOW
## Extra rotation added to the direction of travel, in degrees (for a sprite that is drawn facing up, use 90).
@export_range(-180.0, 180.0, 0.1, "suffix:°") var rotation_offset_degrees := 0.0
## Looks this far ahead along the curve for the direction, which smooths out sharp bends.
@export_range(0.0, 1000.0, 0.5, "or_greater", "suffix:px") var look_ahead := 0.0
## How quickly the rotation follows (0 = at once).
@export_range(0.0, 60.0, 0.1) var rotation_smoothing := 0.0
@export var physics_process_callback := false:
	set(value):
		physics_process_callback = value
		set_process(not value)
		set_physics_process(value)

var _playing := false
var _direction := 1.0
var _current_speed := 0.0
var _path_node: Path2D
var _end_signalled := false
var _smooth_next := false


func _ready() -> void:
	_connect_path()
	_playing = autoplay and not Engine.is_editor_hint()
	_current_speed = speed if acceleration <= 0.0 else 0.0
	set_process(not physics_process_callback)
	set_physics_process(physics_process_callback)
	_apply()


func _enter_tree() -> void:
	_connect_path()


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


func get_current_speed() -> float:
	return _current_speed


func get_path_node() -> Path2D:
	if _path_node != null and is_instance_valid(_path_node):
		return _path_node
	_connect_path()
	return _path_node


func _connect_path() -> void:
	_path_node = null
	if not is_inside_tree():
		return
	var node: Node = get_node_or_null(path) if not path.is_empty() else get_parent()
	if node is Path2D:
		_path_node = node


func get_curve_length() -> float:
	var p := get_path_node()
	return p.curve.get_baked_length() if p != null and p.curve != null else 0.0


func get_progress() -> float:
	var length := get_curve_length()
	return clampf(distance / length, 0.0, 1.0) if length > 0.0 else 0.0


func set_progress(value: float) -> void:
	distance = clampf(value, 0.0, 1.0) * get_curve_length()


func get_remaining() -> float:
	return maxf(get_curve_length() - distance, 0.0)


## The distance along the curve of the point nearest to [param world_position].
func get_nearest_distance(world_position: Vector2) -> float:
	var p := get_path_node()
	if p == null or p.curve == null:
		return 0.0
	return p.curve.get_closest_offset(p.global_transform.affine_inverse() * world_position)


func snap_to_nearest(world_position: Vector2) -> void:
	distance = get_nearest_distance(world_position)


## Moves on by [param delta] seconds (runs every frame while playing).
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


## The transform (world space) of the curve at [param at_distance], with the offset applied.
func get_frame_at(at_distance: float) -> Transform2D:
	var p := get_path_node()
	if p == null or p.curve == null or p.curve.get_baked_length() <= 0.0:
		return global_transform
	var curve := p.curve
	var length := curve.get_baked_length()
	var o := clampf(at_distance, 0.0, length)
	var frame := curve.sample_baked_with_rotation(o, true)
	var angle := frame.get_rotation()
	if look_ahead > 0.0:
		var ahead := curve.sample_baked(clampf(o + look_ahead, 0.0, length), true)
		var direction := ahead - frame.origin
		if direction.length_squared() > 1e-8:
			angle = direction.angle()
	var position := frame.origin + Vector2.from_angle(angle + PI * 0.5) * lateral_offset
	return p.global_transform * Transform2D(angle, position)


func _apply() -> void:
	var node: Node2D = self
	if not target.is_empty():
		node = get_node_or_null(target) as Node2D
		if node == null:
			return
	if get_path_node() == null:
		return
	var frame := get_frame_at(distance)
	node.global_position = frame.origin
	if rotation_mode == Rotation.FOLLOW:
		var wanted := frame.get_rotation() + deg_to_rad(rotation_offset_degrees)
		if rotation_smoothing > 0.0 and _smooth_next and is_inside_tree():
			var weight := 1.0 - exp(-rotation_smoothing * get_process_delta_time())
			wanted = lerp_angle(node.global_rotation, wanted, clampf(weight, 0.0, 1.0))
		node.global_rotation = wanted
