@tool
class_name SplinePiece
extends Resource
## One kind of object that a [SplineScatter3D] puts along a curve: a fence post, a street lamp, a corner stone.
## Give it a [member mesh] (drawn with one MultiMesh per section, very cheap for hundreds of objects) or a
## [member scene] (instanced one by one, for lamps with lights, doors, scripts, collision).

@export var mesh: Mesh:
	set(value):
		mesh = value
		emit_changed()
## Used instead of [member mesh] when set.
@export var scene: PackedScene:
	set(value):
		scene = value
		emit_changed()
## Material for the mesh. Empty keeps the mesh's own.
@export var material: Material:
	set(value):
		material = value
		emit_changed()
## Moves the object in its own turned frame (x right of the curve, y up, z back).
@export var offset := Vector3.ZERO:
	set(value):
		offset = value
		emit_changed()
@export var rotation_degrees := Vector3.ZERO:
	set(value):
		rotation_degrees = value
		emit_changed()
@export var scale := Vector3.ONE:
	set(value):
		scale = value
		emit_changed()


func is_empty() -> bool:
	return mesh == null and scene == null


## The piece's own transform (offset, rotation, scale).
func get_local_transform() -> Transform3D:
	var basis := Basis.from_euler(rotation_degrees * (PI / 180.0)).scaled(scale)
	return Transform3D(basis, offset)
