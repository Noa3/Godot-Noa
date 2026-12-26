@tool
class_name SplineLine2D
extends Line2D
## A [Line2D] that follows a [Path2D]: a road, a river, a path or a rope seen from above, drawn with Line2D's own
## textures, gradient, joints and caps. The points are placed at an even distance along the curve, so a bend gets as
## many points as it needs. If the path is a [SplinePath2D] the width of each point is used too (the line's width
## times the point's width factor, blended smoothly).
##
## Put it below a [Path2D] (or point [member path] at one) and set [member width] and a texture as for any Line2D.

## The path to follow. Leave empty to use the parent when it is a [Path2D].
@export var path: NodePath:
	set(value):
		path = value
		_connect_path()
		queue_rebuild()
## Distance between the points on the curve, in pixels. Smaller is smoother and costs more points.
@export_range(1.0, 200.0, 0.5, "or_greater", "suffix:px") var segment_length := 8.0:
	set(value):
		segment_length = value
		queue_rebuild()
## Uses the width factors of a [SplinePath2D].
@export var use_point_widths := true:
	set(value):
		use_point_widths = value
		queue_rebuild()

var _connected: Path2D
var _connected_curve: Curve2D
var _queued := false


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


## Builds the points (and the width curve) from the path. Call it yourself after replacing the path's curve with a plain Path2D.
func rebuild() -> void:
	_connect_path()
	var source := get_path_node()
	if source == null or source.curve == null or source.curve.point_count < 2 or source.curve.get_baked_length() <= 0.0:
		points = PackedVector2Array()
		return
	var curve := source.curve
	var length := curve.get_baked_length()
	var count := maxi(2, ceili(length / maxf(segment_length, 0.5)) + 1)
	var space := global_transform.affine_inverse() * source.global_transform
	var result := PackedVector2Array()
	for i in count:
		var o := length * float(i) / float(count - 1)
		result.push_back(space * curve.sample_baked(o, true))
	points = result
	if use_point_widths and source is SplinePath2D:
		var widths := source as SplinePath2D
		var samples := 48
		var biggest := 0.001
		var values := PackedFloat32Array()
		for i in samples + 1:
			var f := widths.get_width_scale(length * float(i) / float(samples))
			values.push_back(f)
			biggest = maxf(biggest, f)
		var shape := Curve.new()
		shape.min_value = 0.0
		shape.max_value = biggest
		for i in samples + 1:
			shape.add_point(Vector2(float(i) / float(samples), values[i]))
		width_curve = shape
