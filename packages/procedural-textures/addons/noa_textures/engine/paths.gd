@tool
class_name MMPaths

const STD_GENDEF_PATH = "res://addons/noa_textures/nodes"

## Tests point this at a copy of the node files to try the minified export format.
static var nodes_path_override : String = ""

static func get_nodes_paths() -> Array:
	if nodes_path_override != "":
		return [ nodes_path_override ]
	return [ STD_GENDEF_PATH ]

static func get_resource_dir() -> String:
	return "res://addons/noa_textures"
