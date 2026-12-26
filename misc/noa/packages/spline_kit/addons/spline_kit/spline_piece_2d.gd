@tool
class_name SplinePiece2D
extends Resource
## One kind of object for a [SplineScatter2D]: a texture (drawn with a MultiMesh, very cheap) or a scene.

## A picture to place. Drawn centered on its position unless [member offset] moves it.
@export var texture: Texture2D:
	set(value):
		texture = value
		emit_changed()
## A scene to place instead of the texture (for objects with their own nodes: collision, animation).
@export var scene: PackedScene:
	set(value):
		scene = value
		emit_changed()
## Shift of the piece against its place, in the piece's own rotation (pixels).
@export var offset := Vector2.ZERO:
	set(value):
		offset = value
		emit_changed()
@export_range(-180.0, 180.0, 0.1, "suffix:°") var rotation_degrees := 0.0:
	set(value):
		rotation_degrees = value
		emit_changed()
@export var scale := Vector2.ONE:
	set(value):
		scale = value
		emit_changed()
@export var modulate := Color.WHITE:
	set(value):
		modulate = value
		emit_changed()


func get_local_transform() -> Transform2D:
	return Transform2D(deg_to_rad(rotation_degrees), scale, 0.0, offset)
