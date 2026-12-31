@tool
class_name LevelBake
extends RefCounted
## Turns LevelBlock3D nodes into ordinary nodes, so a finished level needs nothing of this package.


## Makes the plain nodes for a block: a MeshInstance3D with the same name, transform and materials
## (with lightmap UVs when uv2 is set) and, when the block collides, a StaticBody3D child with one
## CollisionShape3D. The block's other children move over to the new node. The block itself stays as it
## is: the caller puts the result in its place (see swap_in_tree) so it can be undone.
static func bake(block: LevelBlock3D, uv2 := true, uv2_texel := 0.2) -> MeshInstance3D:
	var result := MeshInstance3D.new()
	result.name = block.name
	result.transform = block.transform
	result.mesh = LevelBuild.to_array_mesh(block.level_mesh, block.materials, uv2, uv2_texel)
	result.visible = block.visible
	result.layers = block.layers
	result.cast_shadow = block.cast_shadow
	result.gi_mode = block.gi_mode
	result.gi_lightmap_scale = block.gi_lightmap_scale
	result.material_override = block.material_override
	result.visibility_range_begin = block.visibility_range_begin
	result.visibility_range_end = block.visibility_range_end
	for group in block.get_groups():
		if not str(group).begins_with("_"):
			result.add_to_group(group, true)
	for key in block.get_meta_list():
		result.set_meta(key, block.get_meta(key))
	var shape := LevelBuild.collision_shape(block.level_mesh, block.collision)
	if shape != null:
		var body := StaticBody3D.new()
		body.name = "StaticBody3D"
		body.collision_layer = block.collision_layer
		body.collision_mask = block.collision_mask
		var holder := CollisionShape3D.new()
		holder.name = "CollisionShape3D"
		holder.shape = shape
		body.add_child(holder)
		result.add_child(body)
	return result


## Puts `new_node` where `old_node` is (same parent, same place in the child order), moves the old node's
## own children over and gives the moved nodes the scene owner. The old node is removed from the tree but
## not freed, which is what undo needs: call it again with the two swapped to go back.
static func swap_in_tree(old_node: Node3D, new_node: Node3D) -> void:
	var parent := old_node.get_parent()
	var owner_node := old_node.owner
	var index := old_node.get_index()
	var children := old_node.get_children()
	# going back from a baked node to its block: the first child of the baked node is the collision body
	# bake() made, it belongs to the baked node and stays there
	if new_node is LevelBlock3D and new_node.collision != LevelBuild.Collision.NONE and not children.is_empty() \
			and children[0] is StaticBody3D:
		children.remove_at(0)
	for child in children:
		old_node.remove_child(child)
		new_node.add_child(child)
	parent.remove_child(old_node)
	parent.add_child(new_node, true)
	parent.move_child(new_node, index)
	if owner_node != null:
		new_node.owner = owner_node
		_set_owner_below(new_node, owner_node)


static func _set_owner_below(node: Node, owner_node: Node) -> void:
	for child in node.get_children():
		if child.owner == null or child.owner == node:
			child.owner = owner_node
		_set_owner_below(child, owner_node)


## All LevelBlock3D below root (and root itself).
static func find_blocks(root: Node) -> Array[LevelBlock3D]:
	var found: Array[LevelBlock3D] = []
	if root is LevelBlock3D:
		found.append(root)
	for child in root.get_children():
		found.append_array(find_blocks(child))
	return found
