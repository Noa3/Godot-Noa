@tool
class_name SoftCollider3D
extends Node3D
## A simple shape that soft regions bump into: a hand, an arm, a chair seat, the floor. It is only
## a shape for the soft regions, not a physics body: it does not push anything and it does not
## stop bullets. Put it under a [BoneAttachment3D] or any moving node and it moves along.
##
## A region ignores the shapes that sit on its own bones (a belly region does not collide with the
## capsule of the hips it hangs on). Set [member bone_name] to the bone the shape belongs to.

enum Shape { SPHERE, CAPSULE, PLANE }

const GROUP := &"noa_soft_colliders"

@export var shape := Shape.SPHERE:
	set(value):
		shape = value
		update_gizmos()
@export var enabled := true
## Radius of the sphere or of the capsule's caps, in metres.
@export_range(0.005, 5.0, 0.005, "or_greater", "suffix:m") var radius := 0.05:
	set(value):
		radius = maxf(value, 0.001)
		update_gizmos()
## Total length of a capsule along the node's Y axis, caps included.
@export_range(0.01, 10.0, 0.01, "or_greater", "suffix:m") var height := 0.3:
	set(value):
		height = maxf(value, 0.01)
		update_gizmos()
## The bone that this shape belongs to ("" = none). Regions that are held by this bone ignore the shape.
@export var bone_name := ""
## Shows the shape in the editor and in the game while debugging.
@export var show_debug := false:
	set(value):
		show_debug = value
		_update_debug()

var _debug: MeshInstance3D


func _enter_tree() -> void:
	add_to_group(GROUP)


func _ready() -> void:
	_update_debug()


## [kind, a, b, radius] in world space, for [SoftSolver]. A sphere has a = center; a capsule has
## the two ends of its axis; a plane has a = a point on it and b = its normal (pointing out).
func get_world_data() -> Array:
	var xf := global_transform
	match shape:
		Shape.SPHERE:
			return [SoftSolver.COLLIDER_SPHERE, xf.origin, xf.origin, radius * _scale()]
		Shape.CAPSULE:
			var half := maxf(height * 0.5 - radius, 0.0)
			var up := xf.basis.y.normalized() * half * _scale()
			return [SoftSolver.COLLIDER_CAPSULE, xf.origin - up, xf.origin + up, radius * _scale()]
		_:
			return [SoftSolver.COLLIDER_PLANE, xf.origin, xf.basis.y.normalized(), 0.0]


func _scale() -> float:
	return global_transform.basis.get_scale().x


func _update_debug() -> void:
	if _debug != null:
		_debug.queue_free()
		_debug = null
	if not show_debug or not is_inside_tree():
		return
	_debug = MeshInstance3D.new()
	var material := StandardMaterial3D.new()
	material.albedo_color = Color(0.2, 0.8, 1.0, 0.35)
	material.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	material.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	match shape:
		Shape.SPHERE:
			var mesh := SphereMesh.new()
			mesh.radius = radius
			mesh.height = radius * 2.0
			mesh.radial_segments = 16
			mesh.rings = 8
			_debug.mesh = mesh
		Shape.CAPSULE:
			var mesh := CapsuleMesh.new()
			mesh.radius = radius
			mesh.height = maxf(height, radius * 2.0)
			mesh.radial_segments = 16
			mesh.rings = 4
			_debug.mesh = mesh
		_:
			var mesh := PlaneMesh.new()
			mesh.size = Vector2(2.0, 2.0)
			_debug.mesh = mesh
	_debug.material_override = material
	_debug.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(_debug)


func update_gizmos() -> void:
	if _debug != null:
		_update_debug()
