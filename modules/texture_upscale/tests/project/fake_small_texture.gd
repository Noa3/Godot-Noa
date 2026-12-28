@tool
extends Texture2D
## Stands in for a texture that was exported at a lower resolution: it holds a small image but reports a larger size.

@export var image: Image
@export var factor := 2


func _get_image() -> Image:
	return image


func _get_width() -> int:
	return image.get_width() * factor


func _get_height() -> int:
	return image.get_height() * factor
