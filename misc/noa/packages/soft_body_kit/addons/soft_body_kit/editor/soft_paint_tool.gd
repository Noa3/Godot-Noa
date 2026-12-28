@tool
class_name SoftPaintTool
extends RefCounted
## The logic of the paint tool for soft regions, without any editor UI so that it can be tested:
## finds the point on the mesh under a ray, paints a [SoftRegionMask] there, and makes the overlay
## mesh that shows the painted weights.
##
## Painting happens on the mesh as it is in the editor (the rest pose): pose the skeleton back to
## its rest before painting.

var region: SoftRegion3D
var mesh_instance: MeshInstance3D
## Brush radius in metres (world space).
var radius := 0.05
## Strength of one dab, 0..1.
var strength := 0.5
var mode := SoftRegionMask.PaintMode.ADD
## 0 = hard brush edge, 1 = fully soft.
var softness := 0.7

var _positions: Array = []
var _triangle_mesh: TriangleMesh
var _mesh: Mesh


## Starts painting [param target]. Finds the rig and the mesh through the region's parent. Returns
## false (with a reason in [member problem]) when the region has no rig with a mesh.
func begin(target: SoftRegion3D) -> bool:
	problem = ""
	region = target
	var rig := target.get_parent() as SoftBodyRig3D
	if rig == null:
		problem = "The SoftRegion3D must be a child of a SoftBodyRig3D."
		return false
	mesh_instance = rig.get_node_or_null(rig.mesh_instance) as MeshInstance3D
	if mesh_instance == null or mesh_instance.mesh == null:
		problem = "The rig's Mesh Instance does not point to a MeshInstance3D with a mesh."
		return false
	_mesh = mesh_instance.mesh
	_positions.clear()
	var counts := PackedInt32Array()
	for s in _mesh.get_surface_count():
		var points: PackedVector3Array = _mesh.surface_get_arrays(s)[Mesh.ARRAY_VERTEX]
		_positions.append(points)
		counts.append(points.size())
	_triangle_mesh = _mesh.generate_triangle_mesh()
	if region.mask == null or not region.mask.matches(counts):
		var mask := SoftRegionMask.new()
		mask.reset_for(counts)
		region.mask = mask
	return true


var problem := ""


## The point under a ray given in world space: {"position": local point, "world": world point}, or
## an empty Dictionary.
func raycast(origin: Vector3, direction: Vector3) -> Dictionary:
	if _triangle_mesh == null or mesh_instance == null:
		return {}
	var inverse := mesh_instance.global_transform.affine_inverse()
	var local_origin := inverse * origin
	var local_direction := (inverse.basis * direction).normalized()
	var hit := _triangle_mesh.intersect_ray(local_origin, local_direction)
	if hit.is_empty():
		return {}
	var local: Vector3 = hit["position"]
	return {"position": local, "world": mesh_instance.global_transform * local, "normal": hit["normal"]}


## Paints one dab at a point in mesh space. Returns the number of changed vertices.
func dab(local_position: Vector3) -> int:
	if region == null or region.mask == null:
		return 0
	var scale := mesh_instance.global_transform.basis.get_scale().x
	return region.mask.paint_ball(_positions, local_position, radius / maxf(scale, 0.0001), strength, mode, softness)


## Paints along a ray (convenience for the editor and the tests).
func dab_ray(origin: Vector3, direction: Vector3) -> int:
	var hit := raycast(origin, direction)
	if hit.is_empty():
		return 0
	return dab(hit["position"])


## The overlay mesh: the mesh without its skin, pushed out a little along the normals, with the
## painted weight as vertex colour (blue = a little, red = fully soft; unpainted is invisible).
func make_overlay() -> ArrayMesh:
	var overlay := ArrayMesh.new()
	if _mesh == null or region == null or region.mask == null:
		return overlay
	var lift := radius * 0.04
	for s in _mesh.get_surface_count():
		var arrays := _mesh.surface_get_arrays(s)
		var points: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
		var normals: PackedVector3Array = arrays[Mesh.ARRAY_NORMAL] if arrays[Mesh.ARRAY_NORMAL] != null else PackedVector3Array()
		var weights := region.mask.get_weights(s)
		var colors := PackedColorArray()
		colors.resize(points.size())
		var lifted := PackedVector3Array()
		lifted.resize(points.size())
		for i in points.size():
			var w := weights[i] if i < weights.size() else 0.0
			colors[i] = Color(w, 0.25 * (1.0 - w), 1.0 - w, 0.0 if w <= 0.004 else 0.35 + 0.45 * w)
			lifted[i] = points[i] + (normals[i] * lift if normals.size() == points.size() else Vector3.ZERO)
		var new_arrays := []
		new_arrays.resize(Mesh.ARRAY_MAX)
		new_arrays[Mesh.ARRAY_VERTEX] = lifted
		new_arrays[Mesh.ARRAY_COLOR] = colors
		if arrays[Mesh.ARRAY_INDEX] != null:
			new_arrays[Mesh.ARRAY_INDEX] = arrays[Mesh.ARRAY_INDEX]
		overlay.add_surface_from_arrays(_mesh.surface_get_primitive_type(s), new_arrays)
	return overlay


static func make_overlay_material() -> StandardMaterial3D:
	var material := StandardMaterial3D.new()
	material.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	material.vertex_color_use_as_albedo = true
	material.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	material.cull_mode = BaseMaterial3D.CULL_BACK
	material.render_priority = 5
	return material
