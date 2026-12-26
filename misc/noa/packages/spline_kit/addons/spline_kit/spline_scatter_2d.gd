@tool
class_name SplineScatter2D
extends Node2D
## Places objects along a [Path2D]: fence posts, trees, lamps, stones, road studs, footprints. The 2D version of
## [SplineScatter3D] without the ground. Textures are drawn with one MultiMesh per kind (hundreds of objects cost one
## draw), scenes are instanced. Everything is rebuilt when the curve or a setting changes.
##
## Put it below a [Path2D] (or point [member path] at one) and give it a [SplinePiece2D].

enum Side {
	CENTER,
	LEFT,
	RIGHT,
	BOTH,
}

## The path. Leave empty to use the parent when it is a [Path2D].
@export var path: NodePath:
	set(value):
		path = value
		_connect_path()
		queue_rebuild()
@export_group("Pieces")
## The object that is repeated along the curve.
@export var body: SplinePiece2D:
	set(value):
		_replace_resource(body, value)
		body = value
		queue_rebuild()
## Placed once at the start and at the end of the curve (a gate, a sign, a post that looks different).
@export var start_piece: SplinePiece2D:
	set(value):
		_replace_resource(start_piece, value)
		start_piece = value
		queue_rebuild()
@export var end_piece: SplinePiece2D:
	set(value):
		_replace_resource(end_piece, value)
		end_piece = value
		queue_rebuild()
@export_group("Placement")
@export var side := Side.CENTER:
	set(value):
		side = value
		queue_rebuild()
## Distance between two objects along the curve, in pixels.
@export_range(1.0, 10000.0, 0.5, "or_greater", "suffix:px") var spacing := 48.0:
	set(value):
		spacing = value
		queue_rebuild()
## Stretches the spacing a little so that the objects fill the length exactly (the last one sits at the end).
@export var even_spacing := true:
	set(value):
		even_spacing = value
		queue_rebuild()
@export_range(0.0, 0.95, 0.01) var spacing_jitter := 0.0:
	set(value):
		spacing_jitter = value
		queue_rebuild()
@export_range(0.0, 100000.0, 0.5, "or_greater", "suffix:px") var start_distance := 0.0:
	set(value):
		start_distance = value
		queue_rebuild()
@export_range(0.0, 100000.0, 0.5, "or_greater", "suffix:px") var end_distance := 0.0:
	set(value):
		end_distance = value
		queue_rebuild()
## Sideways distance from the curve (to both sides when [member side] is Both).
@export_range(0.0, 10000.0, 0.5, "or_greater", "suffix:px") var lateral_offset := 0.0:
	set(value):
		lateral_offset = value
		queue_rebuild()
@export_range(0.0, 1000.0, 0.5, "or_greater", "suffix:px") var lateral_jitter := 0.0:
	set(value):
		lateral_jitter = value
		queue_rebuild()
## Turns the objects with the curve.
@export var align_to_curve := true:
	set(value):
		align_to_curve = value
		queue_rebuild()
## Turns objects at the sides a quarter turn, so that they face the curve (lamps that look at the road).
@export var face_curve := false:
	set(value):
		face_curve = value
		queue_rebuild()
@export_range(0.0, 180.0, 0.1, "suffix:°") var random_rotation_degrees := 0.0:
	set(value):
		random_rotation_degrees = value
		queue_rebuild()
@export_range(0.01, 20.0, 0.01, "or_greater") var scale_min := 1.0:
	set(value):
		scale_min = value
		queue_rebuild()
@export_range(0.01, 20.0, 0.01, "or_greater") var scale_max := 1.0:
	set(value):
		scale_max = value
		queue_rebuild()
@export var seed := 1:
	set(value):
		seed = value
		queue_rebuild()
@export_range(1, 1000000, 1, "or_greater") var max_count := 20000:
	set(value):
		max_count = value
		queue_rebuild()

const _CHILD_PREFIX := "SplineScatter"

var _connected: Path2D
var _connected_curve: Curve2D
var _queued := false
var _plan: Array = []
var _count := 0


func _ready() -> void:
	_connect_path()
	rebuild()


func _exit_tree() -> void:
	_disconnect_path()


func get_path_node() -> Path2D:
	if not path.is_empty():
		return get_node_or_null(path) as Path2D
	return get_parent() as Path2D


func queue_rebuild() -> void:
	if _queued or not is_inside_tree():
		return
	_queued = true
	_flush.call_deferred()


func _flush() -> void:
	_queued = false
	if is_inside_tree():
		rebuild()


func _replace_resource(old: Resource, new: Resource) -> void:
	if old != null and old.changed.is_connected(queue_rebuild):
		old.changed.disconnect(queue_rebuild)
	if new != null and not new.changed.is_connected(queue_rebuild):
		new.changed.connect(queue_rebuild)


func _connect_path() -> void:
	_disconnect_path()
	var target := get_path_node() if is_inside_tree() else null
	if target == null:
		return
	_connected = target
	_connected_curve = target.curve
	var source: Signal = target.curve_changed if target.has_signal("curve_changed") else (target.curve.changed if target.curve != null else Signal())
	if not source.is_null() and not source.is_connected(queue_rebuild):
		source.connect(queue_rebuild)


func _disconnect_path() -> void:
	if _connected != null and is_instance_valid(_connected):
		if _connected.has_signal("curve_changed") and _connected.curve_changed.is_connected(queue_rebuild):
			_connected.curve_changed.disconnect(queue_rebuild)
		if _connected_curve != null and _connected_curve.changed.is_connected(queue_rebuild):
			_connected_curve.changed.disconnect(queue_rebuild)
	_connected = null
	_connected_curve = null


## Number of objects at the last rebuild.
func get_object_count() -> int:
	return _count


## The places of the last rebuild: one Dictionary per object with "transform" (Transform2D in this node's space),
## "piece" (the [SplinePiece2D]) and "offset" (meters along the curve).
func get_plan() -> Array:
	return _plan


## Works out where the objects go. Does not create nodes.
func compute_plan() -> Array:
	var plan: Array = []
	var source := get_path_node()
	if source == null or source.curve == null or source.curve.get_baked_length() <= 0.0:
		return plan
	var curve := source.curve
	var length := curve.get_baked_length()
	var to_node := global_transform.affine_inverse() * source.global_transform
	var rng := RandomNumberGenerator.new()
	rng.seed = seed
	var first := start_distance
	var last := length - end_distance
	if last < first:
		return plan
	if start_piece != null:
		_add(plan, start_piece, first, curve, to_node, rng, false)
	if end_piece != null and last > first:
		_add(plan, end_piece, last, curve, to_node, rng, false)
	if body != null:
		var span := last - first
		var count := 0
		var step := maxf(spacing, 0.5)
		if start_piece != null or end_piece != null:
			# Keep the ends for the special pieces.
			var inner_start := first + step
			var inner_end := last - step * 0.5
			var o := inner_start
			while o < inner_end and plan.size() < max_count:
				_add(plan, body, o + _jitter(rng, step), curve, to_node, rng, true)
				o += step
		else:
			if even_spacing and span > 0.0:
				var intervals := maxi(1, roundi(span / step))
				step = span / float(intervals)
				count = intervals + 1
			else:
				count = int(span / step) + 1
			for i in count:
				if plan.size() >= max_count:
					break
				_add(plan, body, first + step * i + (_jitter(rng, step) if i > 0 and i < count - 1 else 0.0), curve, to_node, rng, true)
	return plan


func _jitter(rng: RandomNumberGenerator, step: float) -> float:
	return rng.randf_range(-spacing_jitter, spacing_jitter) * step * 0.5 if spacing_jitter > 0.0 else 0.0


func _add(plan: Array, piece: SplinePiece2D, o: float, curve: Curve2D, to_node: Transform2D, rng: RandomNumberGenerator, randomize: bool) -> void:
	var length := curve.get_baked_length()
	o = clampf(o, 0.0, length)
	var frame := curve.sample_baked_with_rotation(o, true)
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
	for sgn in sides:
		var lateral := lateral_offset * sgn
		if randomize and lateral_jitter > 0.0:
			lateral += rng.randf_range(-lateral_jitter, lateral_jitter)
		# Right of the direction of travel is frame.y in a y-down world.
		var position := frame.origin + frame.y * lateral
		var angle := frame.get_rotation() if align_to_curve else 0.0
		if face_curve and sgn != 0.0:
			angle += -PI * 0.5 * sgn
		if randomize and random_rotation_degrees > 0.0:
			angle += deg_to_rad(rng.randf_range(-random_rotation_degrees, random_rotation_degrees))
		var scale_factor := 1.0
		if randomize and scale_max != scale_min:
			scale_factor = rng.randf_range(minf(scale_min, scale_max), maxf(scale_min, scale_max))
		elif scale_min != 1.0:
			scale_factor = scale_min
		var placed := Transform2D(angle, Vector2.ONE * scale_factor, 0.0, position)
		plan.push_back({"transform": to_node * placed * piece.get_local_transform(), "piece": piece, "offset": o})


## Throws away the objects and builds them again.
func rebuild() -> void:
	_connect_path()
	for child in get_children(true):
		if child.name.begins_with(_CHILD_PREFIX):
			remove_child(child)
			child.queue_free()
	_plan = compute_plan()
	_count = _plan.size()
	# Group the pictures by piece, one MultiMesh each; scenes one by one.
	var groups := {}
	var scene_index := 0
	for entry in _plan:
		var piece: SplinePiece2D = entry["piece"]
		if piece.scene != null:
			var instance := piece.scene.instantiate()
			if instance is Node2D:
				instance.name = "%sScene%d" % [_CHILD_PREFIX, scene_index]
				scene_index += 1
				add_child(instance, false, Node.INTERNAL_MODE_BACK)
				(instance as Node2D).transform = entry["transform"]
			else:
				instance.queue_free()
		elif piece.texture != null:
			if not groups.has(piece):
				groups[piece] = []
			groups[piece].append(entry["transform"])
	var group_index := 0
	for piece: SplinePiece2D in groups:
		var transforms: Array = groups[piece]
		var multimesh := MultiMesh.new()
		multimesh.transform_format = MultiMesh.TRANSFORM_2D
		multimesh.use_colors = piece.modulate != Color.WHITE
		var quad := QuadMesh.new()
		quad.size = piece.texture.get_size()
		multimesh.mesh = quad
		multimesh.instance_count = transforms.size()
		for i in transforms.size():
			multimesh.set_instance_transform_2d(i, transforms[i])
			if multimesh.use_colors:
				multimesh.set_instance_color(i, piece.modulate)
		var node := MultiMeshInstance2D.new()
		node.name = "%sMulti%d" % [_CHILD_PREFIX, group_index]
		group_index += 1
		node.multimesh = multimesh
		node.texture = piece.texture
		add_child(node, false, Node.INTERNAL_MODE_BACK)
