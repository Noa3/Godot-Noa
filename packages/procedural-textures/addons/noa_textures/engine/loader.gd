@tool
class_name MMLoader
extends Node

var predefined_generators : Dictionary = {}
var predefined_functions : Dictionary = {}

var external_export_targets : Dictionary = {}

var current_project_path : String = ""


const CHECK_PREDEFINED : bool = false

const USER_EXPORT_DIR : String = "user://export_targets"
const SHARED_NODES_DIR : String = "user://shared_nodes"


# Node descriptions are read from nodes/<type>.mmg the first time a graph uses them. A game
# only touches the few files of the node types its textures contain.
func has_predefined(node_type : String) -> bool:
	return get_predefined(node_type) != null

func get_predefined(node_type : String):
	if predefined_generators.has(node_type):
		return predefined_generators[node_type]
	if node_type.is_empty() or not node_type.is_valid_filename():
		return null
	for path in MMPaths.get_nodes_paths():
		var file_path : String = path+"/"+node_type+".mmg"
		if FileAccess.file_exists(file_path):
			var file : FileAccess = FileAccess.open(file_path, FileAccess.READ)
			if file != null:
				predefined_generators[node_type] = string_to_dict_tree(file.get_as_text())
				return predefined_generators[node_type]
	return null

func update_predefined_generators()-> void:
	predefined_generators = {}

func get_material_nodes() -> Array:
	var rv : Array = Array()
	for g in get_generator_list():
		var generator = get_predefined(g)
		if generator.has("type") and generator.type == "material_export":
			if generator.has("shader_model") and generator.shader_model.has("name"):
				rv.push_back({ name=g, label=generator.shader_model.name })
	return rv

func get_predefined_global(g : String) -> String:
	var generator = get_predefined(g)
	if generator == null or ! generator.has("shader_model") or ! generator.shader_model.has("global"):
		return ""
	return generator.shader_model.global

func generator_name_from_path(path : String) -> String:
	return path.get_basename().get_file()

const REPLACE_MULTILINE_STRINGS_PROCESS_ITEMS : Array = [ "code", "custom", "global", "instance", "preview_shader", "template" ]
const REPLACE_MULTILINE_STRINGS_WALK_ITEMS : Array = [ "shader_model", "nodes", "template", "files" ]
const REPLACE_MULTILINE_STRINGS_WALK_CHILDREN : Array = [ "exports" ]

static func replace_multiline_strings_with_arrays(data, walk_children : bool = false):
	if data is Dictionary:
		for k in data.keys():
			if k in REPLACE_MULTILINE_STRINGS_PROCESS_ITEMS:
				if data[k] is String:
					data[k] = data[k].replace("    ", "\t")
					if data[k].find("\n") != -1:
						data[k] = Array(data[k].split("\n"))
			elif walk_children or k in REPLACE_MULTILINE_STRINGS_WALK_ITEMS:
				data[k] = replace_multiline_strings_with_arrays(data[k])
			elif k in REPLACE_MULTILINE_STRINGS_WALK_CHILDREN:
				data[k] = replace_multiline_strings_with_arrays(data[k], true)
	elif data is Array:
		for i in data.size():
			data[i] = replace_multiline_strings_with_arrays(data[i])
	return data

static func replace_arrays_with_multiline_strings(data, walk_children : bool = false):
	if data is Dictionary:
		for k in data.keys():
			if k in REPLACE_MULTILINE_STRINGS_PROCESS_ITEMS:
				if data[k] is Array:
					data[k] = "\n".join(PackedStringArray(data[k]))
			elif walk_children or k in REPLACE_MULTILINE_STRINGS_WALK_ITEMS:
				data[k] = replace_arrays_with_multiline_strings(data[k])
			elif k in REPLACE_MULTILINE_STRINGS_WALK_CHILDREN:
				data[k] = replace_arrays_with_multiline_strings(data[k], true)
	elif data is Array:
		for i in data.size():
			data[i] = replace_arrays_with_multiline_strings(data[i])
	return data

static func string_to_dict_tree(string_data : String) -> Dictionary:
	var test_json_conv : JSON = JSON.new()
	if test_json_conv.parse(string_data) == OK and test_json_conv.data is Dictionary:
		return replace_arrays_with_multiline_strings(test_json_conv.data)
	return {}

static func dict_tree_to_string(data : Dictionary) -> String:
	return JSON.stringify(replace_multiline_strings_with_arrays(data.duplicate(true)), "\t", true)

static func interpret_file_name(file_name : String, path : String = "", file_extension : String = "", node = null, additional_identifiers : Dictionary[String, String] = {}, resolution : String = "") -> String:
	for i in additional_identifiers:
		file_name = file_name.replace(i, additional_identifiers[i])

	if node and node.has_meta("file_path"):
		var save_path : String = node.get_meta("file_path")
		file_name = file_name.replace("$project", save_path.get_file().trim_suffix("."+save_path.get_extension()))
	else:
		file_name = file_name.replace("$project", "unnamed_project")

	if file_extension != "" and not file_name.ends_with(file_extension):
		file_name += file_extension

	if resolution:
		file_name = file_name.replace("$resolution", resolution)

	if "$idx" in file_name:
		if path:
			var idx := 1
			while FileAccess.file_exists(path.path_join(file_name).replace("$idx", str(idx).pad_zeros(2))):
				idx += 1
			file_name = file_name.replace("$idx", str(idx).pad_zeros(2))
		else:
			file_name = file_name.replace("$idx", str(1).pad_zeros(2))

	return file_name

func load_gen(filename: String):
	var file : FileAccess = FileAccess.open(filename, FileAccess.READ)
	if file != null:
		var data = string_to_dict_tree(file.get_as_text())
		if data != null:
			current_project_path = filename.get_base_dir()
			var generator = await create_gen(data)
			if generator:
				generator.set_meta("file_path", filename)
			current_project_path = ""
			return generator
	return null

func save_gen(filename : String, generator) -> void:
	var file : FileAccess = FileAccess.open(filename, FileAccess.WRITE)
	if file != null:
		generator.set_meta("file_path", filename)
		var data = generator.serialize()
		data.name = filename.get_file().get_basename()
		data.node_position = { x=0, y=0 }
		for k in [ "uids", "export_paths" ]:
			if data.has(k):
				data.erase(k)
		file.store_string(dict_tree_to_string(data))
		file.close()
		mm_loader.update_predefined_generators()


func add_to_gen_graph(gen_graph, generators, connections, position : Vector2 = Vector2(0, 0)) -> Dictionary:
	var rv = { generators=[], connections=[] }
	var gennames = {}
	for n in generators:
		var g = await create_gen(n)
		if g != null:
			g.orig_name = g.name
			var orig_name = g.name
			if gen_graph.add_generator(g):
				g.position += position
				rv.generators.append(g)
			gennames[orig_name] = g.name
		else:
			print("Cannot create gen "+str(n))
	for c in connections:
		if gennames.has(c.from):
			c.from = gennames[c.from]
		if gennames.has(c.to):
			c.to = gennames[c.to]
		if gen_graph.connect_children(gen_graph.get_node(NodePath(c.from)), c.from_port, gen_graph.get_node(NodePath(c.to)), c.to_port):
			rv.connections.append(c)
		else:
			print("Cannot connect %s:%d to %s:%d" % [c.from, c.from_port, c.to, c.to_port])
	return rv

func fix_data(data : Dictionary) -> Dictionary:
	if data.has("nodes") and data.has("connections") and data.has("label") and data.label == "HBAO":
		data.type = "hbao"
		data.erase("nodes")
		data.erase("connections")
	elif data.has("shader_model") and data.shader_model.has("name") and data.shader_model.name == "Levels":
		data.erase("shader_model")
		data.type = "height_blend_levels"
	return data

const GEN_DIR : String = "res://addons/noa_textures/engine/nodes/"

# The generator classes are loaded when a graph first needs them, so a game that never
# generates textures does not compile them at startup.
func _new_gen(script_name : String):
	return load(GEN_DIR + script_name + ".gd").new()

func create_gen(data : Dictionary, fix : bool = true):
	if fix:
		data = fix_data(data)
	var guess = [
		{ keyword="shader_model/preview_shader", type="gen_material" },
		{ keyword="connections", type="gen_graph" },
		{ keyword="nodes", type="gen_graph" },
		{ keyword="shader_model", type="gen_shader" },
		{ keyword="model_data", type="gen_shader" },
		{ keyword="widgets", type="gen_remote" }
	]
	var types = {
		material_export = "gen_material",
		buffer = "gen_buffer",
		image = "gen_image",
		iterate_buffer = "gen_iterate_buffer",
		ios = "gen_ios",
		switch = "gen_switch",
		comment = "gen_comment",
		reroute = "gen_reroute",
		comment_line = "gen_comment_line",
		portal = "gen_portal",
		texture_input = "gen_project_texture",
	}
	var generator = null
	for g in guess:
		var guessed = true
		var d = data
		for k in g.keyword.split("/"):
			if ! d.has(k):
				guessed = false
				break
			d = d[k]
		if guessed:
			generator = _new_gen(g.type)
			break
	if generator == null and data.has("type"):
		if types.has(data.type):
			generator = _new_gen(types[data.type])
		else:
			var predefined = get_predefined(data.type)
			if predefined != null:
				generator = await create_gen(predefined, false)
				if generator == null:
					print("Cannot find description for "+data.type)
				else:
					generator.model = data.type
		if generator != null:
			generator.name = data.type
	if generator == null:
		print("LOADER: data not supported:"+str(data))
	if generator != null:
		var status = await generator.deserialize(data)
	return generator

func get_generator_list() -> Array:
	var rv = []
	for p in MMPaths.get_nodes_paths():
		var dir : DirAccess = DirAccess.open(p)
		if dir != null:
			dir.list_dir_begin()
			var f = dir.get_next()
			while f != "":
				if f.right(4) == ".mmg":
					var n = f.left(f.length()-4)
					if rv.find(n) == -1:
						rv.push_back(n)
				f = dir.get_next()
	rv.sort()
	return rv

# External export targets

static func get_export_file_name(material_name : String, export_name : String) -> String:
	export_name = export_name.to_lower()
	export_name = export_name.replace(" ", "_")
	export_name = export_name.replace("/", "_")
	export_name = export_name.replace(".", "_")
	return material_name+"_export_"+export_name+".mme"

func load_external_export_targets():
	var dir = DirAccess.open(USER_EXPORT_DIR)
	if ! dir:
		print("Cannot open "+USER_EXPORT_DIR)
		return
	var rv : Dictionary = {}
	dir.list_dir_begin()
	var file_name : String = dir.get_next()
	while file_name != "":
		if file_name.get_extension() == "mme":
			var file : FileAccess = FileAccess.open(USER_EXPORT_DIR.path_join(file_name), FileAccess.READ)
			if file != null:
				var export_data : Dictionary = string_to_dict_tree(file.get_as_text())
				if export_data != {}:
					var material : String = export_data.material
					if file_name != get_export_file_name(material, export_data.name):
						print("Warning, %s has an incorrect name" % file_name)
					if ! external_export_targets.has(material):
						external_export_targets[material] = { exports={}, files=[] }
					external_export_targets[material].exports[export_data.name] = export_data
					external_export_targets[material].files.append(file_name)
		file_name = dir.get_next()

func get_external_export_targets(material_name : String) -> Dictionary:
	return external_export_targets[material_name].exports if external_export_targets.has(material_name) else {}

func save_export_target(material_name : String, export_target_name : String, export_target : Dictionary) -> String:
	var file_name : String = get_export_file_name(material_name, export_target_name)
	var file : FileAccess = FileAccess.open(USER_EXPORT_DIR.path_join(file_name), FileAccess.WRITE)
	if file != null:
		export_target.name = export_target_name
		file.store_string(dict_tree_to_string(export_target))
	return file_name

func update_external_export_targets(material_name : String, export_targets : Dictionary):
	var dir : DirAccess = DirAccess.open("")
	DirAccess.make_dir_absolute(USER_EXPORT_DIR)
	var files = []
	for k in export_targets.keys():
		files.append(save_export_target(material_name, k, export_targets[k]))
	if ! external_export_targets.has(material_name):
		external_export_targets[material_name] = { exports={}, files=[] }
	external_export_targets[material_name].exports = export_targets
	for f in external_export_targets[material_name].files:
		if files.find(f) == -1:
			dir.remove_at(USER_EXPORT_DIR.path_join(f))
	external_export_targets[material_name].files = files
