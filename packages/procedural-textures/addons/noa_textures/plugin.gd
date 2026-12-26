@tool
extends EditorPlugin
## Editor side of the package: autoloads, inspector buttons and the export filter.
## Nothing in this file or in editor/ is used by a running game.

const AUTOLOADS : Dictionary = {
	"mm_logger": "res://addons/noa_textures/engine/logger.gd",
	"mm_io_types": "res://addons/noa_textures/engine/io_types.gd",
	"mm_loader": "res://addons/noa_textures/engine/loader.gd",
	"mm_deps": "res://addons/noa_textures/engine/dependencies.gd",
	"mm_renderer": "res://addons/noa_textures/engine/multi_renderer.gd",
	"mm_preprocessor": "res://addons/noa_textures/engine/preprocessor.gd",
	"TextureGraphs": "res://addons/noa_textures/runtime/texture_graphs.gd",
}

var _export_plugin : EditorExportPlugin
var _inspector_plugin : EditorInspectorPlugin
var _graph_editor : TextureGraphEditor

func _enable_plugin() -> void:
	for autoload_name in AUTOLOADS:
		add_autoload_singleton(autoload_name, AUTOLOADS[autoload_name])

func _disable_plugin() -> void:
	for autoload_name in AUTOLOADS:
		remove_autoload_singleton(autoload_name)

func _enter_tree() -> void:
	_export_plugin = preload("res://addons/noa_textures/editor/export_plugin.gd").new()
	add_export_plugin(_export_plugin)
	_inspector_plugin = preload("res://addons/noa_textures/editor/inspector_plugin.gd").new()
	add_inspector_plugin(_inspector_plugin)
	_inspector_plugin.open_graph_editor = open_recipe
	_graph_editor = TextureGraphEditor.new()
	_graph_editor.visible = false
	EditorInterface.get_editor_main_screen().add_child(_graph_editor)
	if OS.get_environment("NOA_TEXTURES_SELFTEST") != "":
		_selftest.call_deferred()

func _exit_tree() -> void:
	remove_export_plugin(_export_plugin)
	remove_inspector_plugin(_inspector_plugin)
	if _graph_editor != null:
		_graph_editor.queue_free()
		_graph_editor = null

func _has_main_screen() -> bool:
	return true

func _make_visible(visible : bool) -> void:
	if _graph_editor != null:
		_graph_editor.visible = visible

func _get_plugin_name() -> String:
	return "Textures"

func _get_plugin_icon() -> Texture2D:
	return EditorInterface.get_editor_theme().get_icon("Image", "EditorIcons")

## Opens a .ptex file in the texture graph editor.
func open_recipe(recipe_path : String) -> void:
	EditorInterface.set_main_screen_editor("Textures")
	_graph_editor.open_file(recipe_path)

## Used by the package's own tests: NOA_TEXTURES_SELFTEST="<recipe>|<screenshot.png>" opens the recipe, waits
## for the previews, saves a picture of the editor window and quits.
func _selftest() -> void:
	var parts : PackedStringArray = OS.get_environment("NOA_TEXTURES_SELFTEST").split("|")
	await get_tree().create_timer(2.0).timeout
	EditorInterface.set_main_screen_editor("Textures")
	var shared : PackedStringArray = PackedStringArray()
	for c in ["GraphInspector", "GraphSearchPopup", "GraphBlackboard", "GraphFloatingPanel"]:
		shared.push_back("%s=%s" % [c, ClassDB.class_exists(c)])
	print("NOA_TEXTURES shared graph classes: ", ", ".join(shared))
	if parts[0] == "preview":
		await _selftest_preview(parts[1], parts[2] if parts.size() > 2 else "res://addons/noa_textures/examples/rusted_metal.ptex")
		return
	if parts[0] == "undo":
		await _selftest_undo(parts[1])
		return
	if parts[0] == "edit":
		await _selftest_edit(parts[1])
		return
	if parts[0] == "new":
		await _graph_editor.new_graph()
	else:
		await _graph_editor.open_file(parts[0])
	await _graph_editor.wait_for_previews()
	for i in 30:
		await get_tree().process_frame
	var image : Image = get_tree().root.get_texture().get_image()
	image.save_png(parts[1])
	print("NOA_TEXTURES_SELFTEST done, nodes: ", _graph_editor._nodes.size())
	get_tree().quit()

## Builds a small graph through the editor's own functions, saves it, loads it again and checks it.
## NOA_TEXTURES_SELFTEST="edit|<screenshot.png>"; prints "SELFTEST edit: ok" or the failures.
func _selftest_edit(screenshot : String) -> void:
	var failures : PackedStringArray = PackedStringArray()
	await _graph_editor.new_graph()
	var noise : String = await _graph_editor.add_node_of_type("perlin", Vector2(0, 0))
	var colorize : String = await _graph_editor.add_node_of_type("colorize", Vector2(260, 0))
	var material : String = "Material"
	if noise == "" or colorize == "":
		failures.push_back("could not add nodes (%s, %s)" % [noise, colorize])
	else:
		_graph_editor.connect_nodes(noise, 0, colorize, 0)
		_graph_editor.connect_nodes(colorize, 0, material, 0)
		var proxy : TextureGraphNodeProxy = _graph_editor.select_node(noise)
		if proxy == null:
			failures.push_back("no properties for the noise node")
		else:
			proxy.set("scale_x", 9)
			if int(proxy.get("scale_x")) != 9:
				failures.push_back("parameter did not change")
	# Texture Input: pick a project picture (a file property) and use it as a normal map
	var input_node : String = await _graph_editor.add_node_of_type("texture_input", Vector2(0, 260))
	var picture : String = "res://addons/noa_textures/examples/inputs/brick_normal.png"
	if input_node == "":
		failures.push_back("could not add Texture Input")
	else:
		var input_proxy : TextureGraphNodeProxy = _graph_editor.select_node(input_node)
		input_proxy.set("texture", picture)
		input_proxy.set("kind", 1)
		if str(input_proxy.get("texture")) != picture:
			failures.push_back("Texture Input did not keep the file")
	await _graph_editor.wait_for_previews()
	var file : String = "user://selftest_edit.ptex"
	_graph_editor.path = file
	_graph_editor.save()
	var data : Dictionary = JSON.parse_string(FileAccess.get_file_as_string(file))
	var types : Array = []
	for n in data.get("nodes", []):
		types.push_back(n.get("type", ""))
	for t in ["perlin", "colorize", "material"]:
		if not types.has(t):
			failures.push_back("saved file has no %s node (%s)" % [t, types])
	var link_ok : bool = false
	for c in data.get("connections", []):
		if c.get("from") == noise and c.get("to") == colorize:
			link_ok = true
	if not link_ok:
		failures.push_back("saved file lost the connection")
	var scale_ok : bool = false
	for n in data.get("nodes", []):
		if n.get("name") == noise and int(n.get("parameters", {}).get("scale_x", -1)) == 9:
			scale_ok = true
	if not scale_ok:
		failures.push_back("saved file lost the parameter")
	# open it again: same nodes
	await _graph_editor.open_file(file)
	await _graph_editor.wait_for_previews()
	if _graph_editor._nodes.size() != 4:
		failures.push_back("reopened graph has %d nodes, expected 4" % _graph_editor._nodes.size())
	# parameters in the editor's Inspector dock: only there, not in this window
	_graph_editor._set_params_place(true, false)
	_graph_editor.select_node(noise)
	if EditorInterface.get_inspector().get_edited_object() != _graph_editor._proxy:
		failures.push_back("the Inspector dock does not show the parameters of the selected node")
	if _graph_editor._inspector_panel != null and _graph_editor._inspector_panel.visible:
		failures.push_back("the floating inspector is still visible when the dock is chosen")
	_graph_editor._set_params_place(false, false)
	if _graph_editor._inspector_panel != null and not _graph_editor._inspector_panel.visible:
		failures.push_back("the floating inspector did not come back")
	# the node search: "blur" must find blur nodes (works with the shared popup and the fallback)
	var popup : Node = _graph_editor._popup
	popup.set_search_text("blur")
	var found : int = popup.get_result_ids().size() if popup.has_method("get_result_ids") else -1
	if found == 0:
		failures.push_back("searching for 'blur' found nothing")
	print("SELFTEST search 'blur': ", found, " results (", popup.get_class(), ")")
	_graph_editor.select_node(_graph_editor._nodes.keys()[0])
	for i in 30:
		await get_tree().process_frame
	get_tree().root.get_texture().get_image().save_png(screenshot)
	print("SELFTEST edit: ", "ok" if failures.is_empty() else "FAILED " + str(failures))
	get_tree().quit()

## Changes a graph through the editor, then undoes and redoes everything and compares the graph at every step.
## NOA_TEXTURES_SELFTEST="undo|<screenshot.png>"
func _selftest_undo(screenshot : String) -> void:
	var e : TextureGraphEditor = _graph_editor
	var failures : PackedStringArray = PackedStringArray()
	await e.new_graph()
	var states : Array = [ e._snapshot() ]
	var labels : PackedStringArray = PackedStringArray(["new graph"])
	var noise : String = await e.add_node_of_type("perlin", Vector2(0, 0))
	states.push_back(e._snapshot()); labels.push_back("add perlin")
	var colorize : String = await e.add_node_of_type("colorize", Vector2(260, 0))
	states.push_back(e._snapshot()); labels.push_back("add colorize")
	e.connect_nodes(noise, 0, colorize, 0)
	states.push_back(e._snapshot()); labels.push_back("connect noise > colorize")
	e.connect_nodes(colorize, 0, "Material", 0)
	states.push_back(e._snapshot()); labels.push_back("connect colorize > Material")
	var proxy : TextureGraphNodeProxy = e.select_node(noise)
	proxy.set("scale_x", 5)
	proxy.set("scale_x", 7)
	proxy.set("scale_x", 9)   # three edits of one slider: one step
	states.push_back(e._snapshot()); labels.push_back("scale_x 9")
	e._nodes[noise].position_offset = Vector2(40, 60)
	e._on_end_node_move()
	states.push_back(e._snapshot()); labels.push_back("move noise")
	e._delete_nodes_request([StringName(colorize)] as Array[StringName])
	states.push_back(e._snapshot()); labels.push_back("delete colorize")
	# undo everything, one step at a time
	for i in range(states.size() - 1, 0, -1):
		e.undo()
		await e.wait_for_restore()
		if e._snapshot() != states[i - 1]:
			failures.push_back("undo of '%s' did not give the state before it" % labels[i])
	# redo everything
	for i in range(1, states.size()):
		e.redo()
		await e.wait_for_restore()
		if e._snapshot() != states[i]:
			failures.push_back("redo of '%s' did not give the state after it" % labels[i])
	# the keyboard handler (the engine delivers the keys; xvfb cannot inject them reliably)
	var key : InputEventKey = InputEventKey.new()
	key.keycode = KEY_Z
	key.ctrl_pressed = true
	key.pressed = true
	var used : bool = e._handle_undo_key(key)
	await e.wait_for_restore()
	if not used or e._snapshot() != states[states.size() - 2]:
		failures.push_back("Ctrl+Z did not undo")
	key.keycode = KEY_Y
	e._handle_undo_key(key)
	await e.wait_for_restore()
	if e._snapshot() != states[states.size() - 1]:
		failures.push_back("Ctrl+Y did not redo")
	await e.wait_for_previews()
	for i in 20:
		await get_tree().process_frame
	get_tree().root.get_texture().get_image().save_png(screenshot)
	print("SELFTEST undo: ", "ok" if failures.is_empty() else "FAILED " + str(failures))
	get_tree().quit()

## Opens a recipe, renders the 3D material preview in the background and takes a picture of each shape.
## NOA_TEXTURES_SELFTEST="preview|<screenshot.png>|<recipe.ptex>"
func _selftest_preview(screenshot : String, recipe : String) -> void:
	var e : TextureGraphEditor = _graph_editor
	var failures : PackedStringArray = PackedStringArray()
	await e.open_file(recipe)
	var preview : TextureGraphMaterialPreview = e._material_preview
	if preview == null:
		failures.push_back("no 3D preview in the editor")
	else:
		# two quick changes: only the newest is rendered, the editor does not wait
		preview.request_update(JSON.stringify(e._snapshot()))
		preview.request_update(JSON.stringify(e._snapshot()))
		var waited : int = 0
		while preview.rendered_count == 0 and waited < 600:
			await get_tree().create_timer(0.2).timeout
			waited += 1
		if preview.rendered_count == 0:
			failures.push_back("the 3D preview was not rendered")
		elif preview.last_result == null or not preview.last_result.has_channel("albedo"):
			failures.push_back("the preview result has no albedo texture")
		elif preview.get_preview_material().albedo_texture == null:
			failures.push_back("the preview material has no albedo texture")
		print("SELFTEST preview: rendered ", preview.rendered_count, " time(s), channels ", preview.last_result.textures.keys() if preview.last_result != null else [])
		for shape in [1, 2]:
			preview._shape_option.select(shape)
			preview._apply_shape()
			for i in 20:
				await get_tree().process_frame
			get_tree().root.get_texture().get_image().save_png(screenshot.replace(".png", "_%d.png" % shape))
		preview._shape_option.select(0)
		preview._apply_shape()
	await e.wait_for_previews()
	for i in 30:
		await get_tree().process_frame
	get_tree().root.get_texture().get_image().save_png(screenshot)
	print("SELFTEST preview: ", "ok" if failures.is_empty() else "FAILED " + str(failures))
	get_tree().quit()
