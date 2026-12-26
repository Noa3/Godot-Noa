@tool
class_name DecalRibbon3D
extends Node3D
## Leaves one unbroken mark on the ground behind whatever it is attached to: a tyre track, a skid mark,
## the trail of something dragged, a smear of blood. Put one on every wheel.
##
## The mark is a single ribbon, not a row of decals: the path is smoothed into a curve, the pieces share their
## edges, the texture runs by the length driven, and the ribbon lies on bumps and slopes. It grows cheaply
## while driving (a short mesh in front is rebuilt, everything behind is left alone), fades in at its start and
## out at its end, and fades by age. See [RibbonStyle] for the look and [RibbonBuilder] for the mesh.
##
## The width follows [member wheel_load], the strength and the darkness follow [member slip]: a wheel that
## spins or is locked by the brake leaves a darker, smeared mark. If this node is a child of a
## [VehicleWheel3D], contact and slip are read from it. Mud and snow get a raised edge when the style has one.
##
## The style comes from the [member style] you set, or from the [DecalLibrary] of the [DecalManager] by
## [member kind], by the surface below (see [DecalSurface]) and by the weather, so the same wheel leaves a dust
## track on dry ground and a dark wet one on rain. When the style changes the ribbon is continued with the new one
## (same edge, same length, no fade between).

@export var active := true
@export var kind: StringName = &"tyre"
## Use this style and not the library's. Leave empty to take the library's by kind, surface and weather.
@export var style: RibbonStyle
## Width of the track relative to the style's (a wide tyre: more than 1).
@export_range(0.1, 10.0, 0.01, "or_greater") var width_scale := 1.0
## The strength of the mark relative to the style's.
@export_range(0.0, 2.0, 0.01) var strength := 1.0
## How much the wheel is loaded (1 = normal). Changes the width by [member RibbonStyle.load_width].
@export_range(0.0, 4.0, 0.01, "or_greater") var wheel_load := 1.0
## 0 = rolling, 1 = locked or spinning (brake, burnout, drift): the mark gets darker and smeared.
@export_range(0.0, 1.0, 0.01) var slip := 0.0
## Work out the slip from the direction the node points to (-Z) and the direction it moves: a car that drifts sideways.
@export var slip_from_heading := false
## Offset to the side of the node (the track is at the wheel, not at the middle of the car).
@export_range(-5.0, 5.0, 0.01, "or_greater", "or_less", "suffix:m") var side_offset := 0.0
@export_flags_3d_physics var ground_mask := 1
## The rays start this high above the node and reach this far below it.
@export_range(0.0, 20.0, 0.01, "suffix:m") var ray_up := 0.6
@export_range(0.0, 50.0, 0.01, "suffix:m") var ray_down := 1.5
## Slower than this (meters per second) leaves nothing.
@export_range(0.0, 20.0, 0.01, "suffix:m/s") var min_speed := 0.2
## Most sections of all ribbons of this node (about [member RibbonStyle.sample_spacing] x 12 meters each); the oldest go first.
@export_range(2, 2000, 1) var max_sections := 120
## Follow the wetness of the [DecalManager].
@export var follow_weather := true

signal strand_started(strand: RibbonStrand)
signal strand_finished(strand: RibbonStrand)

## A short loss of ground contact (a bump, a hop, a ray that misses for a frame) does not end the ribbon: it waits this long
## for the ground to come back and then goes on in the same ribbon. Longer in the air ends it.
@export_range(0.0, 2.0, 0.01, "suffix:s") var contact_grace := 0.3
## Width, strength and slip are averaged over about this time, so that one jumpy frame does not show as a notch in the edge.
@export_range(0.0, 1.0, 0.01, "suffix:s") var smoothing := 0.12

var _manager: DecalManager
var _strand: RibbonStrand
var _strands: Array[RibbonStrand] = []
var _has_last := false
var _last_style: RibbonStyle
var _time := 0.0
var _timer := 0.0
var _last_raw := Vector3.ZERO
var _last_velocity := Vector3.ZERO
var _space: PhysicsDirectSpaceState3D
var _query: PhysicsRayQueryParameters3D
var _exclude: Array[RID] = []
# True right after a change of style: the next ribbon continues the last one.
var _joinable := false
var _lost := 0.0
# Direction of travel (flat, smoothed), the side offset is taken across it and not across the wheel's axis.
var _direction := Vector3.ZERO
var _smooth_attrs := Vector4.ZERO
var _has_attrs := false
var _style_cache: RibbonStyle
var _style_collider := 0
var _style_weather := -1
var _style_time := -10.0
var _budget_ticks := 0


func _ready() -> void:
	if Engine.is_editor_hint():
		set_physics_process(false)
		set_process(false)
		return
	add_to_group(&"floating_origin_listener")
	_manager = DecalManager.of(self)
	_query = PhysicsRayQueryParameters3D.new()
	_query.collision_mask = ground_mask
	_find_exclusions()


# The ray must not hit the car it starts in: all collision objects above this node are left out.
func _find_exclusions() -> void:
	_exclude.clear()
	var node := get_parent()
	while node != null:
		var body := node as CollisionObject3D
		if body != null:
			_exclude.append(body.get_rid())
		node = node.get_parent()


func _exit_tree() -> void:
	if not Engine.is_editor_hint():
		clear()


## Start again (after a teleport): the ribbon so far stays, the next piece begins somewhere else.
func reset() -> void:
	end_strand()
	_has_last = false


## Remove all marks of this node.
func clear() -> void:
	for strand in _strands:
		strand.free_all()
	_strands.clear()
	_strand = null


func get_strand_count() -> int:
	return _strands.size()


func get_section_count() -> int:
	var count := 0
	for strand in _strands:
		count += strand.get_section_count()
	return count


## The ribbon that is growing now (null while standing or in the air).
func get_current_strand() -> RibbonStrand:
	return _strand


## Close the ribbon that is growing: it fades out at its end. The next movement starts a new one.
func end_strand() -> void:
	if _strand != null:
		var ended := _strand
		_strand.finish(_time)
		_strand = null
		_joinable = false
		strand_finished.emit(ended)


func _physics_process(delta: float) -> void:
	_time += delta
	_space = get_world_3d().direct_space_state if is_inside_tree() else null
	if _space == null:
		return
	var contact := true
	var wheel := get_parent() as VehicleWheel3D
	var wheel_slip := slip
	if wheel != null:
		contact = wheel.is_in_contact()
		wheel_slip = clampf(1.0 - wheel.get_skidinfo(), 0.0, 1.0) if contact else 0.0
	var side := _direction.cross(Vector3.UP) if _direction != Vector3.ZERO else global_basis.x
	var origin := global_position + side * side_offset
	var hit := _ray(origin) if (active and contact) else {}
	if hit.is_empty():
		# The ground may be back in the next frames: wait before ending the ribbon.
		_lost += delta
		if _lost > contact_grace or not active:
			end_strand()
			_has_last = false
			_has_attrs = false
		return
	_lost = 0.0
	var point: Vector3 = hit["position"]
	if not _has_last:
		_last_raw = point
		_has_last = true
		return
	var moved := point - _last_raw
	var flat := Vector3(moved.x, 0.0, moved.z)
	var distance := flat.length()
	var speed := distance / maxf(delta, 1e-5)
	if speed < min_speed:
		# Standing still: the ribbon ends here (otherwise it would be a dot that grows into a blob).
		end_strand()
		_last_raw = point
		_has_attrs = false
		return
	_last_velocity = moved / maxf(delta, 1e-5)
	var heading := flat / distance
	_direction = heading if _direction == Vector3.ZERO else _direction.lerp(heading, 0.3).normalized()
	var current := _resolve_style(hit)
	if current == null or not current.is_usable():
		end_strand()
		_last_raw = point
		return
	if _strand != null and current != _last_style:
		# New ground, new look: continue with the new style at the same edge.
		var ended := _strand
		_strand.finish(_time, false)
		_strand = null
		_joinable = true
		strand_finished.emit(ended)
	if _strand == null:
		_start_strand(current, _last_raw)
		_last_style = current
	var spacing := current.sample_spacing
	var target := _attributes(current, wheel_slip)
	# Average over a short time: a jumpy wheel does not make a notched edge.
	if not _has_attrs or smoothing <= 0.0:
		_smooth_attrs = target
		_has_attrs = true
	else:
		_smooth_attrs = _smooth_attrs.lerp(target, 1.0 - exp(-delta / smoothing))
	var attrs := _smooth_attrs
	# Points at an even distance along the way of this tick.
	var from := _strand.get_last_point() if _strand.get_point_count() > 0 else _last_raw
	var travelled := Vector2(point.x - from.x, point.z - from.z).length()
	var guard := 0
	while travelled >= spacing and guard < 64:
		var step_point := from + (point - from) * (spacing / travelled)
		_strand.add_point(step_point, attrs.x, attrs.y, attrs.z, attrs.w, _time)
		from = step_point
		travelled = Vector2(point.x - from.x, point.z - from.z).length()
		guard += 1
	_strand.set_tip(point, attrs.x, attrs.y, attrs.z, attrs.w, _time)
	_last_raw = point
	_budget_ticks += 1
	if _budget_ticks >= 10:
		_budget_ticks = 0
		_budget()


func _process(delta: float) -> void:
	_timer += delta
	if _timer < 0.25:
		return
	_timer = 0.0
	_update_strands()


## Called by a FloatingOrigin (group floating_origin_listener) after the world was moved by [param offset]:
## the ribbons that are being drawn keep their place and go on from the new position. Call it yourself
## for another way of recentring the world.
func apply_world_shift(offset: Vector3) -> void:
	_last_raw += offset
	if _strand != null:
		_strand.shift_world(offset)
	for strand in _strands:
		if strand != _strand:
			strand.shift_world(offset)


func _update_strands() -> void:
	var wet := 0.0
	if follow_weather and _manager != null and is_instance_valid(_manager):
		wet = _manager.wetness
	var index := 0
	while index < _strands.size():
		var strand := _strands[index]
		if follow_weather:
			strand.set_wetness(wet)
		if not strand.update(_time) and strand != _strand:
			strand.free_all()
			_strands.remove_at(index)
			continue
		index += 1


func _start_strand(current: RibbonStyle, point: Vector3) -> void:
	var container := _container()
	var continues := false
	var start_distance := 0.0
	if not _strands.is_empty() and _joinable:
		var previous := _strands[_strands.size() - 1]
		continues = true
		start_distance = previous.get_end_distance()
		point = previous.get_last_point() if previous.get_point_count() > 0 else point
	_joinable = false
	_strand = RibbonStrand.new(current, container, _ground_at, start_distance, continues)
	_strands.append(_strand)
	strand_started.emit(_strand)
	# The first point lies where the wheel was a step ago.
	var attrs := _attributes(current, slip)
	_strand.add_point(point, attrs.x, attrs.y, attrs.z, attrs.w, _time)
	_strand.set_wetness(_manager.wetness if follow_weather and _manager != null else 0.0)


func _attributes(current: RibbonStyle, wheel_slip: float) -> Vector4:
	var load_factor := 1.0 + current.load_width * (wheel_load - 1.0)
	var width := current.width * width_scale * maxf(load_factor, 0.1)
	var skid := clampf(wheel_slip, 0.0, 1.0)
	if slip_from_heading and _last_velocity.length() > 0.5:
		var forward := -global_basis.z
		var flat_velocity := Vector3(_last_velocity.x, 0.0, _last_velocity.z).normalized()
		var flat_forward := Vector3(forward.x, 0.0, forward.z).normalized()
		skid = maxf(skid, clampf((1.0 - absf(flat_velocity.dot(flat_forward))) * 3.0, 0.0, 1.0))
	# A harder push (skid) leaves a stronger mark.
	var power := clampf(strength * (1.0 + skid * 0.25), 0.0, 2.0)
	return Vector4(width, power, skid, current.berm)


func _resolve_style(hit: Dictionary) -> RibbonStyle:
	if style != null:
		return style
	if _manager == null or not is_instance_valid(_manager):
		_manager = DecalManager.of(self)
	var library := _manager.library
	if library == null:
		return _last_style
	# Looking up the surface walks nodes and material names: do it when the ground below is another object, the weather
	# changed, or now and then (a big ground object can have several surfaces).
	var collider_id: int = hit["collider_id"]
	var weather := _manager.get_weather_state()
	if collider_id == _style_collider and weather == _style_weather and _time - _style_time < 1.0 and _style_cache != null:
		return _style_cache
	var surface := DecalSurface.of(hit.get("collider"), library)
	var found := library.find_ribbon(kind, surface, weather)
	_style_cache = found if found != null else _last_style
	_style_collider = collider_id
	_style_weather = weather
	_style_time = _time
	return _style_cache


func _container() -> Node3D:
	if _manager == null or not is_instance_valid(_manager):
		_manager = DecalManager.of(self)
	return _manager.get_container()


func _ray(point: Vector3) -> Dictionary:
	if _space == null:
		return {}
	if _query == null:
		_query = PhysicsRayQueryParameters3D.new()
		_find_exclusions()
	_query.from = point + Vector3.UP * ray_up
	_query.to = point - Vector3.UP * ray_down
	_query.collision_mask = ground_mask
	_query.exclude = _exclude
	return _space.intersect_ray(_query)


# The ray's answer has "position" and "normal", which is what the ribbon wants.
func _ground_at(point: Vector3) -> Dictionary:
	return _ray(point)


func _budget() -> void:
	var total := get_section_count()
	for strand in _strands:
		total -= strand.get_dying_count()
	var guard := 0
	while total > max_sections and guard < 8:
		var dropped := false
		for strand in _strands:
			if strand.drop_oldest(_time):
				dropped = true
				break
		if not dropped:
			break
		total -= 1
		guard += 1
