class_name FractureData
extends Resource
## The result of [FractureTool]: a mesh cut into pieces, with everything the game needs to break it
## later without any more cutting: a mesh and a convex collision shape for each piece, and the bonds
## between touching pieces (a bond is the cut face two pieces share; a bigger face holds more).
##
## Pieces are numbered 0 to piece_count - 1. All positions are in the space of the source mesh.

## Centre of each piece (its volume centroid). The piece meshes and shapes are centred on this.
@export var piece_origins := PackedVector3Array()
## Volume of each piece in cubic metres.
@export var piece_volumes := PackedFloat32Array()
## Bounding box of each piece in the space of the source mesh.
@export var piece_bounds: Array[AABB] = []
## The mesh of each piece, centred on its origin. The surfaces are the outer surfaces of the source
## mesh that the piece has, and, last, the inside (the cut faces) when the piece has any.
@export var piece_meshes: Array[ArrayMesh] = []
## For each piece mesh surface: the index of the source surface it came from, -1 for the inside.
@export var piece_surface_sources: Array[PackedInt32Array] = []
## Convex collision shape of each piece, centred on its origin.
@export var piece_shapes: Array[ConvexPolygonShape3D] = []
## The bonds: piece [member bond_a] touches piece [member bond_b] over [member bond_areas] square metres.
@export var bond_a := PackedInt32Array()
@export var bond_b := PackedInt32Array()
@export var bond_areas := PackedFloat32Array()
## Bounding box of the whole source mesh.
@export var bounds := AABB()
## Materials of the source mesh's surfaces (null where the source had none).
@export var outer_materials: Array[Material] = []


func get_piece_count() -> int:
	return piece_origins.size()


func get_bond_count() -> int:
	return bond_a.size()


func get_total_volume() -> float:
	var total := 0.0
	for v in piece_volumes:
		total += v
	return total
