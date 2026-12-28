@tool
class_name RibbonLine3D
extends MeshInstance3D
## A line through points with a width, a colour and a texture: lasers, ropes, selection outlines,
## bullet paths, rivers on a map. It is the counterpart of Unity's Line Renderer, with the same
## settings and the same names in snake_case (see the README for the table).
##
## The line is a flat ribbon. [member alignment] decides how it turns: towards the camera
## ([constant Alignment.VIEW], the default), or lying flat in the node's own plane
## ([constant Alignment.TRANSFORM_Z] and [constant Alignment.LOCAL_Y]).
## Godot already has [Trail3D] for simple trails that follow a node; this node adds what that one
## lacks: points you set yourself, closed lines, rounded corners and end caps and all four of Unity's texture modes.
##
## [b]Custom materials:[/b] set [member GeometryInstance3D.material_override] to your own material.
## With [constant Alignment.VIEW] it has to be a ShaderMaterial whose vertex() calls
## [code]ribbon_vertex()[/code] from ribbon_billboard.gdshaderinc, because the camera-facing offset is done there.
## For the flat alignments any material works.

## How the ribbon turns.
enum Alignment {
	## Always faces the camera (Unity: View).
	VIEW,
	## Lies in the node's XY plane and shows its +Z side (Unity: Transform Z).
	TRANSFORM_Z,
	## Lies in the node's XZ plane and shows its +Y side, for tracks and markings on the ground (Unity has no counterpart).
	LOCAL_Y,
}

## How the colors of the default material are combined with the background.
enum BlendMode {
	## Normal blending.
	MIX,
	## Adds the colour (glow).
	ADD,
}

const _SHADER_MIX := preload("ribbon_mix.gdshader")
const _SHADER_ADD := preload("ribbon_add.gdshader")
const _MITER_LIMIT := 3.0

## The points of the line. In the node's space, or in world space with [member use_world_space].
@export var positions := PackedVector3Array([Vector3(-1, 0, 0), Vector3(1, 0, 0)]):
	set(value):
		positions = value
		queue_rebuild()
## Connects the last point to the first (Unity: Loop).
@export var loop := false:
	set(value):
		loop = value
		queue_rebuild()
## The points are world coordinates, the node's own transform is ignored (Unity: Use World Space).
@export var use_world_space := false:
	set(value):
		use_world_space = value
		_apply_space()
		queue_rebuild()
@export_group("Look")
## Full width of the line in meters. [member width_curve] changes it along the line (Unity: Width Multiplier).
@export_range(0.0, 100.0, 0.001, "or_greater", "suffix:m") var width_multiplier := 0.1:
	set(value):
		width_multiplier = value
		queue_rebuild()
## The width along the line, from the first point (0) to the last one (1), times [member width_multiplier]. Empty means constant.
@export var width_curve: Curve:
	set(value):
		_replace_resource(width_curve, value)
		width_curve = value
		queue_rebuild()
## Colour of the vertices, multiplied with [member color_gradient].
@export var color := Color.WHITE:
	set(value):
		color = value
		queue_rebuild()
## The colour along the line, from the first point (0) to the last one (1). Empty means white.
@export var color_gradient: Gradient:
	set(value):
		_replace_resource(color_gradient, value)
		color_gradient = value
		queue_rebuild()
## Rounds the outside of every corner with this many extra vertices. 0 gives sharp mitered corners (Unity: Corner Vertices).
@export_range(0, 32) var corner_vertices := 0:
	set(value):
		corner_vertices = value
		queue_rebuild()
## Rounds the two ends with this many extra vertices. 0 leaves them flat (Unity: End Cap Vertices).
@export_range(0, 32) var end_cap_vertices := 0:
	set(value):
		end_cap_vertices = value
		queue_rebuild()
@export var alignment := Alignment.VIEW:
	set(value):
		alignment = value
		queue_rebuild()
@export var texture_mode := RibbonGeometry.TextureMode.STRETCH:
	set(value):
		texture_mode = value
		queue_rebuild()
## Tiles per meter along the line for TILE, repeats per segment for REPEAT_PER_SEGMENT, across the line for both.
@export var texture_scale := Vector2.ONE:
	set(value):
		texture_scale = value
		queue_rebuild()
@export_group("Default material")
## The texture of the default material. Leave empty for a plain colour.
@export var texture: Texture2D:
	set(value):
		texture = value
		_apply_material()
@export var blend_mode := BlendMode.MIX:
	set(value):
		blend_mode = value
		_apply_material()

var _mesh := ArrayMesh.new()
var _default_material: ShaderMaterial
var _queued := false
var _built_vertices := 0
var _built_length := 0.0


func _init() -> void:
	mesh = _mesh


func _ready() -> void:
	_apply_space()
	_apply_material()
	rebuild()


func _validate_property(property: Dictionary) -> void:
	# The mesh is made by the node: hide the properties that would replace it.
	if property.name in ["mesh", "skin", "skeleton"]:
		property.usage = PROPERTY_USAGE_NONE


## Rebuilds the mesh later in the frame. Called by every setter, so several changes in one frame cost one rebuild.
func queue_rebuild() -> void:
	if _queued or not is_inside_tree():
		return
	_queued = true
	_flush.call_deferred()


func _flush() -> void:
	_queued = false
	if is_inside_tree():
		rebuild()


## Number of points (Unity: positionCount).
func get_position_count() -> int:
	return positions.size()


## Sets one point (Unity: SetPosition).
func set_position_at(index: int, point: Vector3) -> void:
	positions[index] = point
	queue_rebuild()


func get_position_at(index: int) -> Vector3:
	return positions[index]


## Adds a point at the end.
func add_position(point: Vector3) -> void:
	positions.push_back(point)
	queue_rebuild()


## Removes all points.
func clear_positions() -> void:
	positions = PackedVector3Array()


## Takes the points from a curve, one every [param step] meters (curve of a Path3D, for example).
## [param curve_transform] moves them into this node's space (leave it out when both share the same space).
func set_positions_from_curve(curve: Curve3D, step := 0.5, curve_transform := Transform3D.IDENTITY) -> void:
	var baked := curve.tessellate_even_length(5, maxf(step, 0.01))
	var result := PackedVector3Array()
	for p in baked:
		result.push_back(curve_transform * p)
	if curve.closed and result.size() > 2 and result[0].is_equal_approx(result[result.size() - 1]):
		result.resize(result.size() - 1)
		loop = true
	positions = result


## Removes points that lie closer than [param tolerance] to the line between their neighbors, like Unity's Simplify.
func simplify(tolerance: float) -> void:
	positions = simplified(positions, tolerance)


## Douglas-Peucker on a list of points (the ends stay).
static func simplified(points: PackedVector3Array, tolerance: float) -> PackedVector3Array:
	if points.size() < 3:
		return points
	var keep := PackedByteArray()
	keep.resize(points.size())
	keep[0] = 1
	keep[points.size() - 1] = 1
	var stack: Array[Vector2i] = [Vector2i(0, points.size() - 1)]
	while not stack.is_empty():
		var range_ := stack.pop_back()
		var a := points[range_.x]
		var b := points[range_.y]
		var worst := -1.0
		var worst_index := -1
		for i in range(range_.x + 1, range_.y):
			var closest := Geometry3D.get_closest_point_to_segment(points[i], a, b)
			var d := points[i].distance_to(closest)
			if d > worst:
				worst = d
				worst_index = i
		if worst > tolerance and worst_index >= 0:
			keep[worst_index] = 1
			stack.push_back(Vector2i(range_.x, worst_index))
			stack.push_back(Vector2i(worst_index, range_.y))
	var result := PackedVector3Array()
	for i in points.size():
		if keep[i] == 1:
			result.push_back(points[i])
	return result


## Length of the line in meters as built at the last rebuild.
func get_length() -> float:
	return _built_length


## Number of vertices of the last rebuild.
func get_vertex_count() -> int:
	return _built_vertices


## The points of the ribbon in this node's space, in the order along the line. Trails override it.
func _collect_points() -> PackedVector3Array:
	return positions


func _is_view_aligned() -> bool:
	return alignment == Alignment.VIEW


## The normal of a flat ribbon, in the mesh's space.
func _surface_normal() -> Vector3:
	return Vector3.UP if alignment == Alignment.LOCAL_Y else Vector3.BACK


## Rebuilds the mesh now.
func rebuild() -> void:
	var points := _collect_points()
	_mesh.clear_surfaces()
	_built_vertices = 0
	_built_length = 0.0
	if points.size() < 2:
		return
	# Parameter along the line for the width curve and the gradient.
	var distance := PackedFloat32Array()
	distance.push_back(0.0)
	for i in range(1, points.size()):
		distance.push_back(distance[i - 1] + points[i].distance_to(points[i - 1]))
	var total := distance[distance.size() - 1]
	if loop:
		total += points[points.size() - 1].distance_to(points[0])
	if total <= 0.0:
		return
	var widths := PackedFloat32Array()
	var colors := PackedColorArray()
	var max_width := 0.0
	for i in points.size():
		var t := distance[i] / total
		var width := width_multiplier * (width_curve.sample_baked(t) if width_curve != null else 1.0)
		widths.push_back(maxf(width, 0.0))
		max_width = maxf(max_width, width)
		colors.push_back(color * (color_gradient.sample(t) if color_gradient != null else Color.WHITE))
	var settings := {
		"loop": loop,
		"corner_vertices": corner_vertices,
		"end_cap_vertices": end_cap_vertices,
		"view_aligned": _is_view_aligned(),
		"normal": _surface_normal(),
		"texture_mode": texture_mode,
		"texture_scale": texture_scale,
		"miter_limit": _MITER_LIMIT,
	}
	var built := RibbonGeometry.build(points, widths, colors, settings)
	if built.is_empty():
		return
	_mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, built["arrays"], [], {}, built["flags"])
	var bounds := AABB(points[0], Vector3.ZERO)
	for p in points:
		bounds = bounds.expand(p)
	# Camera-facing offsets are done in the shader, so the mesh's own bounds do not include them.
	_mesh.custom_aabb = bounds.grow(max_width * (_MITER_LIMIT + 1.0) * 0.5)
	_built_vertices = built["vertex_count"]
	_built_length = built["length"]
	_apply_material()


func _apply_space() -> void:
	if not is_inside_tree():
		return
	top_level = use_world_space
	if use_world_space:
		global_transform = Transform3D.IDENTITY


func _apply_material() -> void:
	if material_override != null and material_override != _default_material:
		return
	if _default_material == null or (blend_mode == BlendMode.ADD) != (_default_material.shader == _SHADER_ADD):
		_default_material = ShaderMaterial.new()
		_default_material.shader = _SHADER_ADD if blend_mode == BlendMode.ADD else _SHADER_MIX
	_default_material.set_shader_parameter("albedo_texture", texture)
	_default_material.set_shader_parameter("miter_limit", _MITER_LIMIT)
	material_override = _default_material


func _replace_resource(old: Resource, new: Resource) -> void:
	if old != null and old.changed.is_connected(queue_rebuild):
		old.changed.disconnect(queue_rebuild)
	if new != null and not new.changed.is_connected(queue_rebuild):
		new.changed.connect(queue_rebuild)
