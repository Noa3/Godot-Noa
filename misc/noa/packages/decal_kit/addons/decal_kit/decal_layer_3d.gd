@tool
class_name DecalLayer3D
extends Node3D
## A group of decals that you place by hand in the editor: graffiti on a wall, cracks in a floor, dirt
## in the corners, a stain under a pipe. Select this node, switch on "Paint decals" in the Decal Kit
## panel on the right and click on the surfaces in the 3D view. What you paint is saved with the scene as
## ordinary [Decal] nodes (or cut meshes) below this node, so the game needs no code for them.
##
## Placed decals are static dressing and are not touched by the [DecalManager]'s budget.

## The library the panel offers styles from. Optional: you can also pick a single [DecalStyle] in the panel.
@export var library: DecalLibrary

const META_STYLE := &"decal_kit_style"


## The decals below this node.
func get_decals() -> Array[Node3D]:
	var list: Array[Node3D] = []
	for child in get_children():
		if child is Decal or (child is MeshInstance3D and child.has_meta(META_STYLE)):
			list.append(child)
	return list
