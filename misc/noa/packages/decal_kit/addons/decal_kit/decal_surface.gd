@tool
class_name DecalSurface
extends RefCounted
## Gives a thing that was hit a surface name ("wood", "metal", "flesh"). The name decides which
## style the [DecalLibrary] uses. The developer tags things in the way that suits the project:
##   1. metadata:  node.set_meta("decal_surface", &"metal")   (also visible in the editor's Inspector)
##   2. group:     "surface_metal" or "decal_surface_metal"
##   3. material:  a material name that contains a word of the library's hints ("Wood_Planks_01")
## The thing itself is checked first, then its parents (up to [constant MAX_PARENTS]).

const MAX_PARENTS := 4
const META := &"decal_surface"
const GROUP_PREFIXES: Array[String] = ["decal_surface_", "surface_"]


static func of(thing: Object, library: DecalLibrary = null) -> StringName:
	var node := thing as Node
	if node == null:
		return &""
	var current: Node = node
	for step in range(MAX_PARENTS + 1):
		if current == null:
			break
		var tagged := tag_of(current)
		if tagged != &"":
			return tagged
		current = current.get_parent()
	if library != null:
		# Material names of the thing and of the meshes below it.
		var found := _from_materials(node, library)
		if found != &"":
			return found
	return &""


## The tag set directly on [param node] (metadata first, then groups). Empty = none.
static func tag_of(node: Node) -> StringName:
	if node.has_meta(META):
		return StringName(node.get_meta(META))
	for group in node.get_groups():
		var text := String(group)
		for prefix in GROUP_PREFIXES:
			if text.begins_with(prefix) and text.length() > prefix.length():
				return StringName(text.substr(prefix.length()))
	return &""


static func _from_materials(node: Node, library: DecalLibrary) -> StringName:
	var meshes: Array[Node] = []
	if node is MeshInstance3D:
		meshes.append(node)
	else:
		meshes.append_array(node.find_children("*", "MeshInstance3D", true, false))
		var parent := node.get_parent()
		if parent != null and meshes.is_empty():
			meshes.append_array(parent.find_children("*", "MeshInstance3D", true, false))
	for mesh_node in meshes:
		var instance := mesh_node as MeshInstance3D
		if instance.mesh == null:
			continue
		for index in range(instance.mesh.get_surface_count()):
			var material := instance.get_active_material(index)
			if material == null:
				continue
			var name := material.resource_name
			if name.is_empty() and material.resource_path != "":
				name = material.resource_path.get_file().get_basename()
			var surface := library.surface_for_material(name)
			if surface != &"":
				return surface
	return &""
