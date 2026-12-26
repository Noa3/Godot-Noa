@tool
class_name LevelBlock3D
extends MeshInstance3D
## A block of a level that can be edited as a polygon mesh in the editor.
##
## The node draws a mesh built from `level_mesh` and, if asked, collides with it. Nothing is rebuilt while
## the game runs: the mesh is stored with the scene, only the collision body is made when the node
## enters the tree. For a finished level, bake the blocks (Project > Tools > Level Kit): they become
## plain MeshInstance3D, StaticBody3D and CollisionShape3D nodes with lightmap coordinates, and the
## package is not needed in the exported game any more.

@export var level_mesh: LevelMesh:
	set(value):
		if level_mesh == value:
			return
		if level_mesh != null and level_mesh.changed.is_connected(_on_mesh_changed):
			level_mesh.changed.disconnect(_on_mesh_changed)
		level_mesh = value
		if level_mesh != null:
			level_mesh.changed.connect(_on_mesh_changed)
		rebuild()

## Material of slot 0, 1, 2, ... A face uses the slot named by its material number.
@export var materials: Array[Material] = []:
	set(value):
		materials = value
		rebuild()

@export var collision: LevelBuild.Collision = LevelBuild.Collision.TRIMESH:
	set(value):
		collision = value
		_update_collision()

@export_flags_3d_physics var collision_layer := 1
@export_flags_3d_physics var collision_mask := 1

var _body: StaticBody3D
var _queued := false


func _ready() -> void:
	if mesh == null and level_mesh != null:
		rebuild_now()
	else:
		_update_collision()


func _on_mesh_changed() -> void:
	rebuild()


## Asks for the mesh and collision to be made again. Many changes in one frame lead to one rebuild.
func rebuild() -> void:
	if not is_inside_tree() or _queued:
		return
	_queued = true
	rebuild_now.call_deferred()


## Makes the drawn mesh and the collision again from `level_mesh` now.
func rebuild_now() -> void:
	_queued = false
	if not is_inside_tree():
		return
	mesh = LevelBuild.to_array_mesh(level_mesh, materials) if level_mesh != null else null
	_update_collision()


func _update_collision() -> void:
	if _body != null and is_instance_valid(_body):
		remove_child(_body)
		_body.queue_free()
		_body = null
	if not is_inside_tree() or level_mesh == null or collision == LevelBuild.Collision.NONE:
		return
	var shape := LevelBuild.collision_shape(level_mesh, collision)
	if shape == null:
		return
	_body = StaticBody3D.new()
	_body.name = "LevelCollision"
	_body.collision_layer = collision_layer
	_body.collision_mask = collision_mask
	var holder := CollisionShape3D.new()
	holder.shape = shape
	_body.add_child(holder)
	# internal children are neither shown in the scene tree nor saved with the scene
	add_child(_body, false, Node.INTERNAL_MODE_BACK)


## Puts a baked node in this block's place in the scene (used by Bake, so undo and redo go through this node).
func replace_with_baked(baked: Node3D) -> void:
	LevelBake.swap_in_tree(self, baked)


## The reverse of replace_with_baked.
func restore_from_baked(baked: Node3D) -> void:
	LevelBake.swap_in_tree(baked, self)


## Sets the mesh data back to a snapshot (LevelMesh.snapshot). The editor's undo steps go through this node.
func apply_level_snapshot(snap: Dictionary) -> void:
	if level_mesh != null:
		level_mesh.restore(snap)
