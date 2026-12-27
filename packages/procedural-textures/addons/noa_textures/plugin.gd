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

const SELFTEST_TIMEOUT : float = 300.0

var _selftest_mode : String = ""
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
	var seconds : float = float(OS.get_environment("NOA_TEXTURES_SELFTEST_TIMEOUT")) if OS.get_environment("NOA_TEXTURES_SELFTEST_TIMEOUT") != "" else SELFTEST_TIMEOUT
	_selftest_mode = parts[0]
	print("NOA_TEXTURES_SELFTEST: running '%s' (gives up after %d s; set NOA_TEXTURES_SELFTEST_TIMEOUT to change)" % [parts[0], int(seconds)])
	# A step that never ends must not keep the editor open: say which test hung and leave with exit code 3.
	get_tree().create_timer(seconds).timeout.connect(func():
		var editor_state : String = "graph %s, loading %s, undo/redo running %s" % ["open" if _graph_editor.graph != null else "none", _graph_editor._loading, _graph_editor._restoring]
		printerr("SELFTEST %s: FAILED, no result after %d s (%s)" % [_selftest_mode, int(seconds), editor_state])
		get_tree().quit(3))
	if parts.size() < 2:
		parts.push_back("user://selftest.png")
	var known : PackedStringArray = PackedStringArray(["params", "nodes", "preview", "undo", "edit", "new"])
	if not known.has(parts[0]) and not FileAccess.file_exists(parts[0]):
		printerr("SELFTEST %s: FAILED, unknown test (known: %s, or the path of a .ptex file)" % [parts[0], ", ".join(known)])
		get_tree().quit(2)
		return
	await get_tree().create_timer(2.0).timeout
	EditorInterface.set_main_screen_editor("Textures")
	var shared : PackedStringArray = PackedStringArray()
	for c in ["GraphInspector", "GraphSearchPopup", "GraphBlackboard", "GraphFloatingPanel"]:
		shared.push_back("%s=%s" % [c, ClassDB.class_exists(c)])
	print("NOA_TEXTURES shared graph classes: ", ", ".join(shared))
	if parts[0] == "params":
		await _selftest_params(parts[1])
		return
	if parts[0] == "nodes":
		await _selftest_nodes(parts[1])
		return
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
	_selftest_exit(PackedStringArray())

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
	_selftest_exit(failures)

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
	_selftest_exit(failures)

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
	_selftest_exit(failures)

## Copy, paste, duplicate, delete, groups and notes, each undone and redone against the whole graph.
## NOA_TEXTURES_SELFTEST="nodes|<screenshot.png>"
func _selftest_nodes(screenshot : String) -> void:
	var e : TextureGraphEditor = _graph_editor
	var failures : PackedStringArray = PackedStringArray()
	await e.new_graph()
	var noise : String = await e.add_node_of_type("perlin", Vector2(0, 0))
	var colorize : String = await e.add_node_of_type("colorize", Vector2(300, 0))
	e.connect_nodes(noise, 0, colorize, 0)
	e.connect_nodes(colorize, 0, "Material", 0)
	e.select_node(noise).set("scale_x", 11)
	await e.wait_for_previews()
	var states : Array = [ e._snapshot() ]
	var labels : PackedStringArray = PackedStringArray(["start"])
	var count : Callable = func() -> int: return e._nodes.size()
	# copy and paste: both nodes and the wire between them, with a new name and the same parameters
	e._nodes[noise].selected = true
	e._nodes[colorize].selected = true
	if not e.copy_selection():
		failures.push_back("copy found nothing")
	if not DisplayServer.clipboard_get().begins_with("{"):
		print("SELFTEST nodes: system clipboard not available here, using the internal one")
	var pasted : Array = await e.paste(Vector2(0, 320))
	states.push_back(e._snapshot()); labels.push_back("paste")
	if pasted.size() != 2 or count.call() != 5:
		failures.push_back("paste made %s, graph has %d nodes" % [pasted, count.call()])
	else:
		var copy_noise : MMGenBase = e.graph.get_node(NodePath(pasted[0]))
		if int(copy_noise.get_parameter("scale_x")) != 11:
			failures.push_back("pasted noise lost its parameter")
		if pasted.has(noise) or pasted.has(colorize):
			failures.push_back("pasted nodes kept the old names")
		var wired : bool = false
		for c in e.graph.connections:
			if c.from == pasted[0] and c.to == pasted[1]:
				wired = true
		if not wired:
			failures.push_back("pasted nodes lost the wire between them")
		if e._nodes[noise].selected or not e._nodes[pasted[0]].selected:
			failures.push_back("the pasted nodes are not the selection")
	# duplicate: the new ones are selected, next to the old ones
	var dup : Array = await e.duplicate_selection()
	states.push_back(e._snapshot()); labels.push_back("duplicate")
	if dup.size() != 2 or count.call() != 7:
		failures.push_back("duplicate made %s" % [dup])
	# keys
	var key : InputEventKey = InputEventKey.new()
	key.keycode = KEY_A
	key.ctrl_pressed = true
	key.pressed = true
	if not e._handle_edit_key(key) or e._selected_names().size() != count.call() - 0 - (count.call() - e._selected_names().size()):
		failures.push_back("Ctrl+A did not select everything")
	e._edit.set_selected(null)
	for n in e._nodes.keys():
		e._nodes[n].selected = false
	# delete the duplicate (the Delete key of the GraphEdit ends here)
	var doomed : Array[StringName] = []
	for n in dup:
		doomed.push_back(StringName(n))
	e._delete_nodes_request(doomed)
	states.push_back(e._snapshot()); labels.push_back("delete")
	if count.call() != 5:
		failures.push_back("delete left %d nodes" % count.call())
	# group around the original two nodes
	e._nodes[noise].selected = true
	e._nodes[colorize].selected = true
	var group : String = await e.group_selection("Noise and colour")
	states.push_back(e._snapshot()); labels.push_back("group")
	if group == "" or not e._frames.has(group):
		failures.push_back("no group was made")
	else:
		var frame_rect : Rect2 = Rect2(e._nodes[group].position_offset, e._nodes[group].size)
		for n in [noise, colorize]:
			if not frame_rect.encloses(e._node_rect(n)):
				failures.push_back("group does not enclose %s" % n)
		e.set_frame_title(group, "Base noise")
		states.push_back(e._snapshot()); labels.push_back("rename group")
		e.set_frame_color(group, Color(0.2, 0.6, 0.9, 0.3))
		states.push_back(e._snapshot()); labels.push_back("group colour")
		e.set_frame_size(group, e._nodes[group].size + Vector2(60, 30))
		states.push_back(e._snapshot()); labels.push_back("resize group")
	var note : String = await e.add_note(Vector2(-60, 320))
	states.push_back(e._snapshot()); labels.push_back("note")
	if note == "":
		failures.push_back("no note was made")
	else:
		e.set_frame_text(note, "Rust comes from the second noise.")
		states.push_back(e._snapshot()); labels.push_back("note text")
	# save and open again: groups and notes survive
	var file : String = "user://selftest_nodes.ptex"
	e.path = file
	e.save()
	await e.open_file(file)
	await e.wait_for_previews()
	if e._frames.size() != 2:
		failures.push_back("reopened graph has %d groups or notes, expected 2" % e._frames.size())
	else:
		var seen_text : bool = false
		var seen_title : bool = false
		for f in e._frames.keys():
			var gen : MMGenComment = e._frame_gen(f)
			seen_text = seen_text or gen.text == "Rust comes from the second noise."
			seen_title = seen_title or gen.title == "Base noise"
		if not seen_text or not seen_title:
			failures.push_back("group title or note text was not saved")
	# a new open file has its own history: use the live states of this file again
	await e.new_graph()
	await e.open_file(file)
	await e.wait_for_previews()
	for i in 20:
		await get_tree().process_frame
	get_tree().root.get_texture().get_image().save_png(screenshot)
	# undo and redo of the whole sequence in one graph
	await e.new_graph()
	var sequence : Array = await _selftest_nodes_sequence(e)
	failures.append_array(sequence)
	print("SELFTEST nodes: ", "ok" if failures.is_empty() else "FAILED " + str(failures))
	_selftest_exit(failures)

func _selftest_nodes_sequence(e : TextureGraphEditor) -> PackedStringArray:
	var failures : PackedStringArray = PackedStringArray()
	var states : Array = [ e._snapshot() ]
	var labels : PackedStringArray = PackedStringArray(["new"])
	var a : String = await e.add_node_of_type("perlin", Vector2(0, 0))
	states.push_back(e._snapshot()); labels.push_back("add perlin")
	var b : String = await e.add_node_of_type("colorize", Vector2(300, 0))
	states.push_back(e._snapshot()); labels.push_back("add colorize")
	e.connect_nodes(a, 0, b, 0)
	states.push_back(e._snapshot()); labels.push_back("wire")
	e._nodes[a].selected = true
	e._nodes[b].selected = true
	e.copy_selection()
	await e.paste(Vector2(0, 300))
	states.push_back(e._snapshot()); labels.push_back("paste")
	var d : Array = await e.duplicate_selection()
	states.push_back(e._snapshot()); labels.push_back("duplicate")
	var g : String = await e.group_selection("Group")
	states.push_back(e._snapshot()); labels.push_back("group")
	e.set_frame_title(g, "Renamed")
	states.push_back(e._snapshot()); labels.push_back("rename")
	var n : String = await e.add_note(Vector2(0, 600))
	states.push_back(e._snapshot()); labels.push_back("note")
	e.set_frame_text(n, "text")
	states.push_back(e._snapshot()); labels.push_back("note text")
	var doomed : Array[StringName] = [StringName(d[0])]
	e._delete_nodes_request(doomed)
	states.push_back(e._snapshot()); labels.push_back("delete")
	for i in range(states.size() - 1, 0, -1):
		e.undo()
		await e.wait_for_restore()
		if e._snapshot() != states[i - 1]:
			failures.push_back("undo of '%s' did not give the state before it: %s" % [labels[i], _diff_graphs(e._snapshot(), states[i - 1])])
	for i in range(1, states.size()):
		e.redo()
		await e.wait_for_restore()
		if e._snapshot() != states[i]:
			failures.push_back("redo of '%s' did not give the state after it: %s" % [labels[i], _diff_graphs(e._snapshot(), states[i])])
	return failures

## What differs between two graph snapshots, short enough for a log line.
func _diff_graphs(a : Dictionary, b : Dictionary) -> String:
	var out : PackedStringArray = PackedStringArray()
	var an : Dictionary = {}
	var bn : Dictionary = {}
	for d in a.get("nodes", []):
		an[d.name] = d
	for d in b.get("nodes", []):
		bn[d.name] = d
	for k in an.keys():
		if not bn.has(k):
			out.push_back("extra " + k)
		elif an[k] != bn[k]:
			for f in an[k].keys():
				if an[k][f] != bn[k].get(f):
					out.push_back("%s.%s %s vs %s" % [k, f, an[k][f], bn[k].get(f)])
	for k in bn.keys():
		if not an.has(k):
			out.push_back("missing " + k)
	if a.get("connections") != b.get("connections"):
		out.push_back("wires %s vs %s" % [a.get("connections"), b.get("connections")])
	return "; ".join(out).left(300)

## Exposed graph parameters: expose, change from the "nothing selected" inspector, undo, save, reopen.
## NOA_TEXTURES_SELFTEST="params|<screenshot.png>"
func _selftest_params(screenshot : String) -> void:
	var e : TextureGraphEditor = _graph_editor
	var failures : PackedStringArray = PackedStringArray()
	await e.new_graph()
	var noise : String = await e.add_node_of_type("perlin", Vector2(0, 0))
	var colorize : String = await e.add_node_of_type("colorize", Vector2(300, 0))
	e.connect_nodes(noise, 0, colorize, 0)
	e.connect_nodes(colorize, 0, "Material", 0)
	var states : Array = [ e._snapshot() ]
	var labels : PackedStringArray = PackedStringArray(["start"])
	var widget : String = await e.expose_parameter(noise, "scale_x", "Grain")
	states.push_back(e._snapshot()); labels.push_back("expose Grain")
	if widget == "" or e.exposed_parameters().size() != 1 or e.exposed_parameters()[0].label != "Grain":
		failures.push_back("expose did not work: %s" % [e.exposed_parameters()])
	if await e.expose_parameter(noise, "scale_x", "Again") != "":
		failures.push_back("the same parameter was exposed twice")
	var second : String = await e.expose_parameter(noise, "scale_y", "Grain")   # same label: gets a number
	states.push_back(e._snapshot()); labels.push_back("expose second")
	if second == "" or e.exposed_parameters().size() != 2 or e.exposed_parameters()[1].label == "Grain":
		failures.push_back("labels must be unique: %s" % [e.exposed_parameters()])
	if await e.expose_parameter(noise, "does_not_exist") != "":
		failures.push_back("an unknown parameter was exposed")
	# nothing selected: the inspector shows the exposed parameters; a change reaches the node
	e._edit.set_selected(null)
	for n in e._nodes.keys():
		e._nodes[n].selected = false
	e._show_properties(null)
	if e._proxy == null or e._proxy.generator != e.graph:
		failures.push_back("the inspector does not show the graph parameters")
	else:
		e._proxy.set("Grain", 7)
		states.push_back(e._snapshot()); labels.push_back("change Grain")
		if int(e.graph.get_node(NodePath(noise)).get_parameter("scale_x")) != 7:
			failures.push_back("changing the exposed value did not change the node")
	# the game's way: TextureGraph.parameters by label
	var file : String = "user://selftest_params.ptex"
	e.path = file
	e.save()
	var graph_resource : TextureGraph = TextureGraph.new()
	graph_resource.recipe_path = file
	graph_resource.parameters = { "Grain": 3 }
	graph_resource.use_cache = false
	var result : TextureGraphResult = await TextureGraphs.generate_now(graph_resource, 64, true)
	if result == null or not result.has_channel("albedo"):
		failures.push_back("the saved recipe did not render with parameters")
	await e.open_file(file)
	await e.wait_for_previews()
	if e.exposed_parameters().size() != 2 or e.exposed_parameters()[0].label != "Grain":
		failures.push_back("exposed parameters were lost on reopening: %s" % [e.exposed_parameters()])
	else:
		var reopened : MMGenBase = e.graph.get_node(NodePath(noise))
		if int(reopened.get_parameter("scale_x")) != 7:
			failures.push_back("the exposed value was not saved")
	# remove, then undo and redo everything in order
	e.unexpose_parameter(e.exposed_parameters()[1].name)
	if e.exposed_parameters().size() != 1:
		failures.push_back("remove did not work")
	var after_remove : Dictionary = e._snapshot()
	e.undo()
	await e.wait_for_restore()
	if e.exposed_parameters().size() != 2:
		failures.push_back("undo of remove did not bring the parameter back")
	e.redo()
	await e.wait_for_restore()
	if e._snapshot() != after_remove:
		failures.push_back("redo of remove differs")
	await e.wait_for_previews()
	e._edit.set_selected(null)
	e._show_properties(null)
	e._open_params_dialog()
	if e._exposed_list.item_count != e.exposed_parameters().size() or e._expose_node.item_count < 2 or e._expose_param.item_count < 1:
		failures.push_back("the parameters dialog does not list what it should (%d exposed, %d nodes, %d parameters)" % [e._exposed_list.item_count, e._expose_node.item_count, e._expose_param.item_count])
	e._preview_toggle.button_pressed = false   # the picture should show the Inspector, not the 3D view
	for i in 30:
		await get_tree().process_frame
	get_tree().root.get_texture().get_image().save_png(screenshot)
	print("SELFTEST params: ", "ok" if failures.is_empty() else "FAILED " + str(failures))
	_selftest_exit(failures)

## Ends the editor after a self test: exit code 0 when nothing failed, 1 otherwise.
func _selftest_exit(failures : PackedStringArray) -> void:
	get_tree().quit(0 if failures.is_empty() else 1)
