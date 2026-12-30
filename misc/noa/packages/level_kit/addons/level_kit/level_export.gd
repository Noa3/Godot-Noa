@tool
extends EditorExportPlugin
## Tells the developer when an exported scene still holds editable Level Blocks. They work, but pull
## this package's scripts into the game; baking them (Project > Tools > Level Kit) leaves only plain nodes.

var _warned := {}


func _get_name() -> String:
	return "LevelKitBakeCheck"


func _export_begin(_features: PackedStringArray, _is_debug: bool, _path: String, _flags: int) -> void:
	_warned.clear()


func _export_file(path: String, type: String, _features: PackedStringArray) -> void:
	if type != "PackedScene" or not path.ends_with(".tscn") or _warned.has(path):
		return
	if FileAccess.get_file_as_string(path).contains("level_kit/level_block_3d.gd"):
		_warned[path] = true
		push_warning("Level Kit: %s still has editable Level Blocks. Bake them (Project > Tools > Level Kit) to leave the package out of the game." % path)
