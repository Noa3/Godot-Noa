@tool
class_name SplineScatter3D
extends Node3D
## Puts objects along a curve: fence posts every 2.5 meters, street lamps on the right side, curb stones, rail
## sleepers, trees along a path, a start post and an end post, a special piece at every corner.
## Put it below a [Path3D] (or point [member path] at one). The objects follow the curve while you edit it, can lie on
## uneven ground, and meshes are drawn with MultiMesh (one draw call per section for any number of objects).
##
## Spacing, random offsets, rotation and scale are seeded, so the same settings always give the same result.

enum Side {
	## On the curve itself.
	CENTER,
	## To the left of the walking direction.
	LEFT,
	## To the right.
	RIGHT,
	## On both sides.
	BOTH,
}

## The curve. Leave empty to use the parent node when it is a [Path3D].
@export var path: NodePath:
	set(value):
		path = value
		_connect_path()
		queue_rebuild()
@export_group("Pieces")
## The repeated object.
@export var body: SplinePiece:
	set(value):
		_replace_resource(body, value)
		body = value
		queue_rebuild()
## Placed once at the start of the curve instead of a body piece.
@export var start_piece: SplinePiece:
	set(value):
		_replace_resource(start_piece, value)
		start_piece = value
		queue_rebuild()
## Placed once at the end of the curve instead of a body piece.
@export var end_piece: SplinePiece:
	set(value):
		_replace_resource(end_piece, value)
		end_piece = value
		queue_rebuild()
## Placed where the curve turns by more than [member corner_angle]. A body piece that would stand within
## [member corner_clearance] of it is left out.
@export var corner_piece: SplinePiece:
	set(value):
		_replace_resource(corner_piece, value)
		corner_piece = value
		queue_rebuild()
@export_group("Placement")
@export var side := Side.CENTER:
	set(value):
		side = value
		queue_rebuild()
## Meters between two body pieces.
@export_range(0.05, 1000.0, 0.01, "or_greater", "suffix:m") var spacing := 2.5:
	set(value):
		spacing = value
		queue_rebuild()
## Changes the spacing a little so that the last piece lands exactly on the end (and the first on the start).
@export var even_spacing := true:
	set(value):
		even_spacing = value
		queue_rebuild()
## Random change of the spacing, as a fraction (0.2 = plus or minus 20 percent). Switches [member even_spacing] off.
@export_range(0.0, 0.95, 0.01) var spacing_jitter := 0.0:
	set(value):
		spacing_jitter = value
		queue_rebuild()
## Leave this much of the curve free at the start and at the end.
@export_range(0.0, 1000.0, 0.01, "or_greater", "suffix:m") var start_distance := 0.0:
	set(value):
		start_distance = value
		queue_rebuild()
@export_range(0.0, 1000.0, 0.01, "or_greater", "suffix:m") var end_distance := 0.0:
	set(value):
		end_distance = value
		queue_rebuild()
## Distance from the curve to the side (for LEFT, RIGHT and BOTH).
@export_range(0.0, 100.0, 0.01, "or_greater", "suffix:m") var lateral_offset := 0.0:
	set(value):
		lateral_offset = value
		queue_rebuild()
@export_range(0.0, 20.0, 0.01, "or_greater", "suffix:m") var lateral_jitter := 0.0:
	set(value):
		lateral_jitter = value
		queue_rebuild()
## Height above the curve (or above the ground, with a ground).
@export_range(-10.0, 10.0, 0.01, "or_greater", "or_less", "suffix:m") var height_offset := 0.0:
	set(value):
		height_offset = value
		queue_rebuild()
## Turns objects with the curve (their -Z axis looks along it). Off keeps them upright in the world's axes.
@export var align_to_curve := true:
	set(value):
		align_to_curve = value
		queue_rebuild()
## Turns objects on the sides to look at the curve (street lamps with the arm over the road).
@export var face_curve := false:
	set(value):
		face_curve = value
		queue_rebuild()
@export_range(-180.0, 180.0, 0.1, "suffix:°") var yaw_degrees := 0.0:
	set(value):
		yaw_degrees = value
		queue_rebuild()
@export_range(0.0, 180.0, 0.1, "suffix:°") var random_yaw_degrees := 0.0:
	set(value):
		random_yaw_degrees = value
		queue_rebuild()
@export_range(0.01, 10.0, 0.01, "or_greater") var scale_min := 1.0:
	set(value):
		scale_min = value
		queue_rebuild()
@export_range(0.01, 10.0, 0.01, "or_greater") var scale_max := 1.0:
	set(value):
		scale_max = value
		queue_rebuild()
@export var seed := 1:
	set(value):
		seed = value
		queue_rebuild()
## Stops when this many objects exist (a guard against a typing mistake in the spacing).
@export_range(1, 1000000, 1, "or_greater") var max_count := 20000:
	set(value):
		max_count = value
		queue_rebuild()
@export_group("Corners")
@export_range(5.0, 170.0, 0.5, "suffix:°") var corner_angle := 30.0:
	set(value):
		corner_angle = value
		queue_rebuild()
@export_range(0.0, 100.0, 0.01, "or_greater", "suffix:m") var corner_clearance := 0.0:
	set(value):
		corner_clearance = value
		queue_rebuild()
@export_group("Ground")
## See [SplineMesh3D.ground_mode]. Objects stand on the ground; [member height_offset] is measured from it.
@export var ground_mode := SplineGround.Mode.NONE:
	set(value):
		ground_mode = value
		queue_rebuild()
@export_flags_3d_physics var ground_mask := 1:
	set(value):
		ground_mask = value
		queue_rebuild()
@export var ground_node: NodePath:
	set(value):
		ground_node = value
		queue_rebuild()
## How much objects lean with the slope: 0 stays upright, 1 stands on the ground's normal.
@export_range(0.0, 1.0, 0.01) var align_to_ground := 0.0:
	set(value):
		align_to_ground = value
		queue_rebuild()
## Sinks objects into slopes so that the downhill side does not hang in the air: the object goes down by tan(slope)
## times its half width, times this value. 0 switches it off, 1 puts the uphill edge on the ground.
@export_range(0.0, 2.0, 0.01) var slope_sink := 0.0:
	set(value):
		slope_sink = value
		queue_rebuild()
@export_group("Sections")
## Cuts the MultiMeshes into pieces of this length of curve, each culled on its own. 0 builds one.
@export_range(0.0, 1000.0, 0.5, "or_greater", "suffix:m") var section_length := 64.0:
	set(value):
		section_length = value
		queue_rebuild()
## Mesh pieces further away than this are not drawn. 0 means always.
@export_range(0.0, 5000.0, 1.0, "or_greater", "suffix:m") var view_distance := 0.0:
	set(value):
		view_distance = value
		queue_rebuild()
@export var cast_shadow := GeometryInstance3D.SHADOW_CASTING_SETTING_ON:
	set(value):
		cast_shadow = value
		queue_rebuild()

const _CHILD_PREFIX := "SplineScatter"

var _queued := false
var _connected_path: Path3D
var _count := 0
var _plan: Array = []


func _ready() -> void:
	_connect_path()
	rebuild()


func _exit_tree() -> void:
	_disconnect_path()


func queue_rebuild() -> void:
	if _queued or not is_inside_tree():
		return
	_queued = true
	_flush.call_deferred()


func _flush() -> void:
	_queued = false
	if is_inside_tree():
		rebuild()


func get_path_node() -> Path3D:
	if not path.is_empty():
		return get_node_or_null(path) as Path3D
	return get_parent() as Path3D


func _connect_path() -> void:
	if not is_inside_tree():
		return
	var target := get_path_node()
	if target == _connected_path:
		return
	_disconnect_path()
	_connected_path = target
	if target != null and not target.curve_changed.is_connected(queue_rebuild):
		target.curve_changed.connect(queue_rebuild)


func _disconnect_path() -> void:
	if _connected_path != null and is_instance_valid(_connected_path) and _connected_path.curve_changed.is_connected(queue_rebuild):
		_connected_path.curve_changed.disconnect(queue_rebuild)
	_connected_path = null


func _replace_resource(old: Resource, new: Resource) -> void:
	if old != null and old.changed.is_connected(queue_rebuild):
		old.changed.disconnect(queue_rebuild)
	if new != null and not new.changed.is_connected(queue_rebuild):
		new.changed.connect(queue_rebuild)


## Number of objects at the last rebuild.
func get_object_count() -> int:
	return _count


## The placements of the last rebuild: an Array of Dictionaries with transform (in this node's space), role
## (&"body", &"start", &"end" or &"corner") and offset (meters along the curve).
func get_plan() -> Array:
	return _plan


func _clear() -> void:
	for child in get_children(true):
		if child.name.begins_with(_CHILD_PREFIX):
			remove_child(child)
			child.queue_free()


func rebuild() -> void:
	_connect_path()
	_clear()
	_count = 0
	_plan = []
	var source := get_path_node()
	if source == null or source.curve == null or source.curve.point_count < 2:
		return
	var ground_object: Node = get_node_or_null(ground_node) if not ground_node.is_empty() else null
	var ground := SplineGround.make(self, ground_mode, ground_mask, ground_object)
	_plan = compute_plan(source.curve, source.global_transform, global_transform, ground)
	_count = _plan.size()
	_instantiate(_plan)


## Where everything goes, without making any nodes. [param curve_to_world]: the Path3D's transform. [param self_to_world]:
## this node's transform (the result is in this node's space).
func compute_plan(curve: Curve3D, curve_to_world: Transform3D, self_to_world: Transform3D, ground: SplineGround = null) -> Array:
	var plan: Array = []
	var length := curve.get_baked_length()
	if length < 0.01:
		return plan
	var rng := RandomNumberGenerator.new()
	rng.seed = seed
	var closed := curve.closed
	var from_offset := 0.0 if closed else minf(start_distance, length)
	var to_offset := length if closed else maxf(from_offset, length - end_distance)

	# Body offsets along the curve.
	var offsets: Array[float] = []
	if body != null and not body.is_empty():
		var span := to_offset - from_offset
		var step := spacing
		if spacing_jitter <= 0.0 and even_spacing and span > 0.0:
			var segments := maxi(1, int(round(span / spacing)))
			step = span / float(segments)
			var last := segments if closed else segments + 1
			for i in last:
				offsets.push_back(from_offset + step * i)
		else:
			var o := from_offset
			while o <= to_offset + 1e-4 and offsets.size() < max_count:
				offsets.push_back(o)
				o += maxf(spacing * (1.0 + rng.randf_range(-spacing_jitter, spacing_jitter)), 0.05)
			if closed and not offsets.is_empty() and length - offsets[offsets.size() - 1] < spacing * 0.5:
				offsets.pop_back()

	# Corners.
	var corner_offsets: Array[float] = []
	if corner_piece != null and not corner_piece.is_empty():
		corner_offsets = _find_corners(curve, length, closed)

	var has_start := start_piece != null and not start_piece.is_empty() and not closed
	var has_end := end_piece != null and not end_piece.is_empty() and not closed
	var to_node := self_to_world.affine_inverse() * curve_to_world

	for i in offsets.size():
		if offsets.size() >= 2 and ((i == 0 and has_start) or (i == offsets.size() - 1 and has_end)):
			continue
		var o := offsets[i]
		if corner_clearance > 0.0 and _near_any(o, corner_offsets, corner_clearance, length, closed):
			continue
		_add_placements(plan, &"body", body, o, curve, to_node, self_to_world, ground, rng)
	if has_start:
		_add_placements(plan, &"start", start_piece, from_offset, curve, to_node, self_to_world, ground, rng, false)
	if has_end:
		_add_placements(plan, &"end", end_piece, to_offset, curve, to_node, self_to_world, ground, rng, false)
	for o in corner_offsets:
		_add_placements(plan, &"corner", corner_piece, o, curve, to_node, self_to_world, ground, rng, false)
	if plan.size() > max_count:
		plan.resize(max_count)
	return plan


func _near_any(o: float, list: Array[float], distance: float, length: float, closed: bool) -> bool:
	for c in list:
		var d := absf(o - c)
		if closed:
			d = minf(d, length - d)
		if d < distance:
			return true
	return false


# Offsets where the direction changes by more than corner_angle within about a meter on each side.
func _find_corners(curve: Curve3D, length: float, closed: bool) -> Array[float]:
	var result: Array[float] = []
	var step := 0.25
	var window := 1.0
	var count := int(length / step)
	var best_o := -1.0
	var best_angle := 0.0
	var threshold := deg_to_rad(corner_angle)
	var last_o := -1000.0
	for i in count + 1:
		var o := minf(i * step, length)
		var a := o - window
		var b := o + window
		if not closed and (a < 0.0 or b > length):
			continue
		if closed:
			a = fposmod(a, length)
			b = fposmod(b, length)
		var da := (curve.sample_baked(fposmod(a + window * 0.5, length) if closed else a + window * 0.5) - curve.sample_baked(a)).normalized()
		var db := (curve.sample_baked(b) - curve.sample_baked(fposmod(b - window * 0.5, length) if closed else b - window * 0.5)).normalized()
		var turn := da.angle_to(db)
		if turn >= threshold:
			if turn > best_angle:
				best_angle = turn
				best_o = o
			last_o = o
		elif best_o >= 0.0 and o - last_o > window:
			result.append(best_o)
			best_o = -1.0
			best_angle = 0.0
	if best_o >= 0.0:
		result.append(best_o)
	return result


func _add_placements(plan: Array, role: StringName, piece: SplinePiece, o: float, curve: Curve3D, to_node: Transform3D, self_to_world: Transform3D, ground: SplineGround, rng: RandomNumberGenerator, randomize_fields := true) -> void:
	var sides: Array[float] = []
	match side:
		Side.CENTER:
			sides = [0.0]
		Side.LEFT:
			sides = [-1.0]
		Side.RIGHT:
			sides = [1.0]
		_:
			sides = [-1.0, 1.0]
	var length := curve.get_baked_length()
	var frame := curve.sample_baked_with_rotation(minf(o, length - 0.0005), true, true)
	for sgn in sides:
		var lateral := lateral_offset * sgn
		if randomize_fields:
			lateral += rng.randf_range(-lateral_jitter, lateral_jitter)
		var local := frame.origin + frame.basis.x * lateral + frame.basis.y * height_offset
		var slope_tan := 0.0
		var basis := frame.basis.orthonormalized()
		if not align_to_curve:
			basis = Basis.IDENTITY
		if ground != null and ground.is_active():
			var world := (to_node * Transform3D(Basis.IDENTITY, frame.origin + frame.basis.x * lateral)).origin
			world = self_to_world * world
			var h := ground.height_at(world)
			if not is_nan(h):
				world.y = h + height_offset
				local = _from_world_to_curve(world, self_to_world, to_node)
				if slope_sink > 0.0:
					var n_world := ground.normal_at(world).normalized()
					if n_world.y > 0.05:
						slope_tan = sqrt(maxf(1.0 - n_world.y * n_world.y, 0.0)) / n_world.y
				if align_to_ground > 0.0:
					var n := ground.normal_at(world)
					# n is in world space; bring it to the curve's space
					var n_local := (self_to_world.basis.inverse() * n)
					n_local = to_node.basis.inverse() * n_local
					var target_up := basis.y.slerp(n_local.normalized(), align_to_ground)
					basis = _tilt_basis(basis, target_up)
		var yaw := deg_to_rad(yaw_degrees)
		if face_curve and sgn != 0.0:
			yaw += PI * 0.5 * sgn
		if randomize_fields and random_yaw_degrees > 0.0:
			yaw += deg_to_rad(rng.randf_range(-random_yaw_degrees, random_yaw_degrees))
		basis = basis * Basis(Vector3.UP, yaw)
		if randomize_fields and scale_max != scale_min:
			basis = basis.scaled(Vector3.ONE * rng.randf_range(minf(scale_min, scale_max), maxf(scale_min, scale_max)))
		elif scale_min != 1.0:
			basis = basis.scaled(Vector3.ONE * scale_min)
		if slope_tan > 0.0:
			var half_width := 0.5
			if piece.mesh != null:
				var box := piece.mesh.get_aabb()
				half_width = maxf(box.size.x, box.size.z) * 0.5 * piece.scale.x * basis.get_scale().x
			var down_world := -(self_to_world.basis.inverse() * Vector3.UP)
			local += to_node.basis.inverse() * down_world.normalized() * (slope_tan * half_width * slope_sink)
		var in_curve_space := Transform3D(basis, local) * piece.get_local_transform()
		plan.push_back({"transform": to_node * in_curve_space, "role": role, "offset": o, "piece": piece})


# The point's world position, expressed in the curve's space (the Path3D's local space).
func _from_world_to_curve(world: Vector3, self_to_world: Transform3D, to_node: Transform3D) -> Vector3:
	var in_self := self_to_world.affine_inverse() * world
	return to_node.affine_inverse() * in_self


# Turns the basis so that its up axis becomes target_up, keeping the forward direction as far as possible.
func _tilt_basis(basis: Basis, target_up: Vector3) -> Basis:
	var forward := -basis.z
	var right := forward.cross(target_up).normalized()
	if right.length_squared() < 1e-8:
		return basis
	var up := target_up.normalized()
	var fwd := up.cross(right).normalized()
	return Basis(right, up, -fwd)


func _instantiate(plan: Array) -> void:
	# Group mesh placements by piece and section; scenes one by one.
	var groups := {}
	var scene_index := 0
	for entry in plan:
		var piece: SplinePiece = entry["piece"]
		if piece.scene != null:
			var instance := piece.scene.instantiate()
			if instance is Node3D:
				instance.name = "%s%s%d" % [_CHILD_PREFIX, str(entry["role"]), scene_index]
				scene_index += 1
				instance.transform = entry["transform"]
				add_child(instance, false, Node.INTERNAL_MODE_BACK)
			else:
				instance.queue_free()
			continue
		if piece.mesh == null:
			continue
		var section := 0 if section_length <= 0.0 else int(float(entry["offset"]) / section_length)
		var key := [piece.get_instance_id(), section]
		if not groups.has(key):
			groups[key] = {"piece": piece, "section": section, "transforms": []}
		groups[key]["transforms"].push_back(entry["transform"])
	var index := 0
	for key in groups:
		var group: Dictionary = groups[key]
		var piece: SplinePiece = group["piece"]
		var transforms: Array = group["transforms"]
		var multi := MultiMesh.new()
		multi.transform_format = MultiMesh.TRANSFORM_3D
		multi.mesh = piece.mesh
		multi.instance_count = transforms.size()
		for i in transforms.size():
			multi.set_instance_transform(i, transforms[i])
		var node := MultiMeshInstance3D.new()
		node.name = "%sMulti%d" % [_CHILD_PREFIX, index]
		index += 1
		node.multimesh = multi
		if piece.material != null:
			node.material_override = piece.material
		node.cast_shadow = cast_shadow
		if view_distance > 0.0:
			node.visibility_range_end = view_distance
		add_child(node, false, Node.INTERNAL_MODE_BACK)
