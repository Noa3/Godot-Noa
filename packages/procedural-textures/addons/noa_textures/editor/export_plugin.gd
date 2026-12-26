@tool
extends EditorExportPlugin
## Ships only what the project's texture graphs need:
## - the recipes of graphs that are generated at run time,
## - the node files (nodes/*.mmg) those recipes use, directly or through other nodes,
## - nothing of this for graphs that use baked files.
## The examples, the editor scripts and all other nodes stay out of the export.

const ROOT : String = "res://addons/noa_textures/"

var _files_to_add : Dictionary = {}   # path -> true
var _removed_bytes : int = 0
var _added_bytes : int = 0

func _get_name() -> String:
	return "NoaTextures"

func _export_begin(features : PackedStringArray, is_debug : bool, path : String, flags : int) -> void:
	_files_to_add.clear()
	_removed_bytes = 0
	_added_bytes = 0
	var recipes : Array[String] = []
	_collect_graphs(EditorInterface.get_resource_filesystem().get_filesystem(), recipes)
	var node_types : Dictionary = {}
	for recipe in recipes:
		_files_to_add[recipe] = true
		_collect_node_types(FileAccess.get_file_as_string(recipe), node_types)
	for node_type in node_types.keys():
		_files_to_add[ROOT + "nodes/" + node_type + ".mmg"] = true
	for file_path in _files_to_add.keys():
		var node_type : String = file_path.get_file().get_basename() if file_path.begins_with(ROOT + "nodes/") else ""
		var bytes : PackedByteArray = TextureGraphMinifier.minify(FileAccess.get_file_as_string(file_path), node_type).to_utf8_buffer()
		_added_bytes += bytes.size()
		add_file(file_path, bytes, false)
	print("NoaTextures: %d recipe(s), %d node file(s), %d bytes added to the export" % [recipes.size(), node_types.size(), _added_bytes])

func _export_file(path : String, type : String, features : PackedStringArray) -> void:
	if not path.begins_with(ROOT):
		return
	var relative : String = path.trim_prefix(ROOT)
	# Node files, examples and editor code are only added on purpose (above).
	if relative.begins_with("nodes/") or relative.begins_with("examples/") or relative.begins_with("editor/") or relative == "plugin.gd":
		skip()

func _collect_graphs(directory : EditorFileSystemDirectory, recipes : Array[String]) -> void:
	for i in directory.get_subdir_count():
		_collect_graphs(directory.get_subdir(i), recipes)
	for i in directory.get_file_count():
		if directory.get_file_script_class_name(i) != "TextureGraph":
			continue
		var graph : TextureGraph = load(directory.get_file_path(i)) as TextureGraph
		if graph == null:
			continue
		if not graph.baked_folder.is_empty() and graph.load_baked() != null:
			continue   # baked: the game loads image files, no recipe, no nodes
		if not graph.recipe_path.is_empty() and not recipes.has(graph.recipe_path):
			recipes.push_back(graph.recipe_path)
		elif not graph.recipe_text.is_empty():
			_collect_node_types(graph.recipe_text, _inline_types)

var _inline_types : Dictionary = {}

func _collect_node_types(text : String, found : Dictionary) -> void:
	var parsed = JSON.parse_string(text)
	if parsed != null:
		_walk(parsed, found)

func _walk(value : Variant, found : Dictionary) -> void:
	if value is Dictionary:
		var node_type = value.get("type")
		if node_type is String and not found.has(node_type):
			var node_file : String = ROOT + "nodes/" + node_type + ".mmg"
			if FileAccess.file_exists(node_file):
				found[node_type] = true
				_walk(JSON.parse_string(FileAccess.get_file_as_string(node_file)), found)
		for k in value.keys():
			_walk(value[k], found)
	elif value is Array:
		for v in value:
			_walk(v, found)
