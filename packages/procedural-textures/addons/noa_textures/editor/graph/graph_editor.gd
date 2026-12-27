@tool
class_name TextureGraphEditor
extends VBoxContainer
## Visual editor for texture graphs (.ptex): nodes with a small preview each, wires, a node search,
## and the parameters of the selected node in the Inspector. The graph is the same Material Maker
## graph the generator uses, so what is drawn here is what the game generates.
##
## Look and feel follow the Shader Graph editor: the shared GraphSearchPopup and GraphInspector are
## used when the editor has them, otherwise a plain popup and the normal EditorInspector.

signal file_changed(path : String, dirty : bool)

const CATALOG : String = "res://addons/noa_textures/editor/node_catalog.json"
const EXPOSABLE_TYPES : PackedStringArray = ["float", "size", "enum", "boolean", "color"]
const CLIPBOARD_TAG : String = "noa_textures_nodes"
const GROUP_COLOR : Color = Color(0.85, 0.65, 0.2, 0.25)
const NOTE_COLOR : Color = Color(0.95, 0.9, 0.4, 0.3)
const PORT_COLORS : Dictionary = {
	"f": Color(0.72, 0.72, 0.72),
	"rgb": Color(0.45, 0.82, 0.4),
	"rgba": Color(0.95, 0.78, 0.25),
	"sdf2d": Color(0.35, 0.69, 1.0),
	"sdf3d": Color(0.56, 0.5, 1.0),
	"sdf3dc": Color(0.75, 0.5, 1.0),
	"tex3d": Color(1.0, 0.5, 0.5),
}
const OUTPUT_ENTRY : int = 100000   # catalog id of the "Material" output node

var graph : MMGenGraph
var path : String = ""
var dirty : bool = false

var _toolbar : HFlowContainer   # wraps in a narrow window instead of making the editor wider than the screen
var _edit : GraphEdit
var _inspector_title : Label
var _inspector : Control
var _inspector_is_shared : bool = false
var _status : Label
var _file_label : Label
var _size_option : OptionButton
var _popup : Node
var _dialog : FileDialog
var _timer : Timer
var _catalog : Array = []
var _aliases : Dictionary = {}
var _nodes : Dictionary = {}          # generator name -> GraphNode
var _previews : Dictionary = {}       # generator name -> TextureRect
var _preview_textures : Dictionary = {}
var _preview_size : int = 128
var _preview_run : int = 0
var _proxy : TextureGraphNodeProxy
var _add_position : Vector2 = Vector2.ZERO
var _pending_link : Dictionary = {}   # wire dragged into empty space: { from, port }
var _loading : bool = false
var _stack : Control                  # holds the GraphEdit and, with the shared classes, the floating panels
var _inspector_panel : Control
var _blackboard_panel : Control
var _blackboard : Control
var _panels_use_shared : bool = false
var _doc_id : int = 0                 # grows with every opened file: undo steps of another file are ignored
var _rest_positions : Dictionary = {} # node name -> position after the last recorded change
var _restore_queue : Array = []
var _restoring : bool = false
var _undo_button : Button
var _material_preview : TextureGraphMaterialPreview
var _preview_panel : Control           # floating panel (shared classes) around the 3D preview
var _preview_toggle : Button
var _params_option : OptionButton
var _params_in_dock : bool = false     # parameters in the editor's own Inspector dock instead of this window
var _side : Control                    # the side panel of the split view (without the shared classes)
var _kept_proxies : Array = []         # an inspector may still show the last proxies: keep them alive
var _redo_button : Button
var _frames : Dictionary = {}          # generator name -> GraphFrame (groups and notes, the "comment" generator)
var _frame_widgets : Dictionary = {}   # generator name -> { title, text, color } controls inside the frame
var _frame_edit_before : Dictionary = {}   # graph before the title, text, colour or size of a frame was edited
var _params_dialog : AcceptDialog
var _exposed_list : ItemList
var _expose_node : OptionButton
var _expose_param : OptionButton
var _expose_label : LineEdit
var _expose_param_names : Array = []   # parameter names behind the entries of _expose_param
var _expose_widget_names : Array = []  # widget names behind the entries of _exposed_list
var _clipboard : Dictionary = {}       # the last copied nodes (also put on the system clipboard as JSON)


func _ready() -> void:
	name = "TextureGraphEditor"
	size_flags_horizontal = Control.SIZE_EXPAND_FILL
	size_flags_vertical = Control.SIZE_EXPAND_FILL
	_load_catalog()
	_build_ui()
	set_process_shortcut_input(true)
	visibility_changed.connect(_request_material_preview)
	if Engine.is_editor_hint():
		_set_params_place(bool(EditorInterface.get_editor_settings().get_project_metadata("noa_textures", "params_in_dock", false)), false)
	var ur : EditorUndoRedoManager = _ur()
	if ur != null:
		ur.version_changed.connect(_update_undo_buttons)
	_update_undo_buttons()


func _load_catalog() -> void:
	var text : String = FileAccess.get_file_as_string(CATALOG)
	var data = JSON.parse_string(text)
	if data is Dictionary:
		_catalog = data.get("nodes", [])
		_aliases = data.get("aliases", {})
	_catalog.push_back({ type = "material", name = "Material (output)", category = "Output", output = true })

func _build_ui() -> void:
	_toolbar = HFlowContainer.new()
	add_child(_toolbar)
	_add_button(TTR("New"), new_graph)
	_add_button(TTR("Open..."), _open_dialog)
	_add_button(TTR("Save"), save)
	_add_button(TTR("Save As..."), _save_as_dialog)
	_toolbar.add_child(VSeparator.new())
	_undo_button = _add_button(TTR("Undo"), undo)
	_redo_button = _add_button(TTR("Redo"), redo)
	_toolbar.add_child(VSeparator.new())
	_add_button(TTR("Add Node"), _add_from_button)
	_add_button(TTR("Arrange"), arrange_nodes)
	_add_button(TTR("Group"), func(): group_selection()).tooltip_text = TTR("Draw a group around the selected nodes (Ctrl+G)")
	_add_button(TTR("Note"), func(): add_note()).tooltip_text = TTR("Add a note with free text")
	_add_button(TTR("Graph Parameters"), _open_params_dialog).tooltip_text = TTR("Choose which node parameters the game can change")
	_preview_toggle = _add_button(TTR("3D Preview"), func(): pass)
	_preview_toggle.toggle_mode = true
	_preview_toggle.button_pressed = true
	_preview_toggle.tooltip_text = TTR("The finished material on a sphere, a cube or a tiled plane")
	_preview_toggle.toggled.connect(_set_material_preview_visible)
	_toolbar.add_child(VSeparator.new())
	var label : Label = Label.new()
	label.text = TTR("Preview")
	_toolbar.add_child(label)
	_size_option = OptionButton.new()
	for s in [64, 128, 256]:
		_size_option.add_item("%d px" % s, s)
	_size_option.select(1)
	_size_option.item_selected.connect(func(i): _preview_size = _size_option.get_item_id(i); _request_previews())
	_toolbar.add_child(_size_option)
	_toolbar.add_child(VSeparator.new())
	_add_button("-", func(): _edit.zoom = maxf(_edit.zoom / 1.2, 0.2))
	_add_button(TTR("Fit"), _frame_all)
	_add_button("+", func(): _edit.zoom = minf(_edit.zoom * 1.2, 2.0))
	_toolbar.add_child(VSeparator.new())
	var params_label : Label = Label.new()
	params_label.text = TTR("Parameters")
	_toolbar.add_child(params_label)
	_params_option = OptionButton.new()
	_params_option.add_item(TTR("In this window"), 0)
	_params_option.add_item(TTR("In the Inspector dock"), 1)
	_params_option.tooltip_text = TTR("Where the parameters of the selected node are shown. Only one place at a time.")
	_params_option.item_selected.connect(func(i): _set_params_place(_params_option.get_item_id(i) == 1))
	_toolbar.add_child(_params_option)
	_file_label = Label.new()
	_file_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	_toolbar.add_child(_file_label)

	_panels_use_shared = ClassDB.class_exists("GraphFloatingPanel") and ClassDB.class_exists("GraphInspector") and ClassDB.class_exists("GraphBlackboard")
	_stack = Control.new()
	_stack.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_stack.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_stack.clip_contents = true
	add_child(_stack)
	_edit = GraphEdit.new()
	_edit.right_disconnects = true
	_edit.minimap_enabled = true
	_edit.show_menu = false   # its zoom buttons sat on top of the first node; the toolbar has zoom buttons
	_edit.connection_request.connect(_connection_request)
	_edit.disconnection_request.connect(_disconnection_request)
	_edit.delete_nodes_request.connect(_delete_nodes_request)
	_edit.popup_request.connect(_popup_request)
	_edit.connection_to_empty.connect(_connection_to_empty)
	_edit.node_selected.connect(_node_selected)
	_edit.gui_input.connect(_edit_gui_input)
	_edit.end_node_move.connect(_on_end_node_move)
	_edit.node_deselected.connect(func(_n): _show_properties(null))

	if _panels_use_shared:
		# Like the Shader Graph editor: the graph fills the area, the Inspector and the node list float above it.
		_edit.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
		_stack.add_child(_edit)
		_make_inspector(null)
		_inspector_panel = ClassDB.instantiate("GraphFloatingPanel")
		_inspector_panel.set_title(TTR("Node"))
		_inspector_panel.set_content(_inspector)
		_inspector_panel.set_default_layout(Vector2(12, 12), Vector2(320, 420), true, false)
		_stack.add_child(_inspector_panel)
		_blackboard = ClassDB.instantiate("GraphBlackboard")
		_blackboard.entry_selected.connect(_blackboard_entry_selected)
		_blackboard.entry_activated.connect(_blackboard_entry_selected)
		_blackboard.entry_remove_requested.connect(_blackboard_entry_removed)
		_blackboard_panel = ClassDB.instantiate("GraphFloatingPanel")
		_blackboard_panel.set_title(TTR("Nodes"))
		_blackboard_panel.set_content(_blackboard)
		_blackboard_panel.set_default_layout(Vector2(12, 52), Vector2(240, 360), false, false)
		_stack.add_child(_blackboard_panel)
		_material_preview = TextureGraphMaterialPreview.new()
		_preview_panel = ClassDB.instantiate("GraphFloatingPanel")
		_preview_panel.set_title(TTR("Material"))
		_preview_panel.set_content(_material_preview)
		_preview_panel.set_default_layout(Vector2(12, 12), Vector2(320, 280), true, true)
		_stack.add_child(_preview_panel)
		_inspector_panel.layout_changed.connect(_save_panel_layout)
		_blackboard_panel.layout_changed.connect(_save_panel_layout)
		_preview_panel.layout_changed.connect(_save_panel_layout)
		_preview_panel.close_requested.connect(func(): _preview_toggle.button_pressed = false)
		_stack.resized.connect(func():
			_inspector_panel.fit_in_parent()
			_blackboard_panel.fit_in_parent()
			_preview_panel.fit_in_parent())
		_restore_panel_layout()
	else:
		var split : HSplitContainer = HSplitContainer.new()
		split.size_flags_vertical = Control.SIZE_EXPAND_FILL
		_stack.add_child(split)
		split.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
		_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		split.add_child(_edit)
		var side : VBoxContainer = VBoxContainer.new()
		_side = side
		side.custom_minimum_size.x = 300
		split.add_child(side)
		_inspector_title = Label.new()
		_inspector_title.text = TTR("Select a node to edit its parameters.")
		_inspector_title.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		side.add_child(_inspector_title)
		_make_inspector(side)
		_material_preview = TextureGraphMaterialPreview.new()
		_material_preview.custom_minimum_size.y = 300
		side.add_child(_material_preview)

	_status = Label.new()
	_status.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	add_child(_status)

	_make_popup()
	_dialog = FileDialog.new()
	_dialog.access = FileDialog.ACCESS_RESOURCES
	_dialog.add_filter("*.ptex", TTR("Texture graph"))
	_dialog.size = Vector2i(700, 450)
	_dialog.file_selected.connect(_dialog_file_selected)
	add_child(_dialog)
	_timer = Timer.new()
	_timer.one_shot = true
	_timer.wait_time = 0.3
	_timer.timeout.connect(_refresh_previews)
	add_child(_timer)
	_update_file_label()

func _add_button(text : String, callback : Callable) -> Button:
	var b : Button = Button.new()
	b.text = text
	b.pressed.connect(callback)
	_toolbar.add_child(b)
	return b

func TTR(text : String) -> String:
	return TranslationServer.translate(text)

const LAYOUT_KEY : String = "noa_textures_graph_panels"

func _save_panel_layout() -> void:
	if not Engine.is_editor_hint():
		return
	var state : Dictionary = { inspector = _inspector_panel.get_state(), nodes = _blackboard_panel.get_state(), preview = _preview_panel.get_state() }
	EditorInterface.get_editor_settings().set_project_metadata("noa_textures", LAYOUT_KEY, state)

func _restore_panel_layout() -> void:
	if not Engine.is_editor_hint():
		return
	var state = EditorInterface.get_editor_settings().get_project_metadata("noa_textures", LAYOUT_KEY, {})
	if state is Dictionary:
		if state.has("inspector"):
			_inspector_panel.set_state(state.inspector)
		if state.has("nodes"):
			_blackboard_panel.set_state(state.nodes)
		if state.has("preview"):
			_preview_panel.set_state(state.preview)

## Fills the node list (the Blackboard) from the graph: one entry per node, shown by its type.
var _blackboard_names : Dictionary = {}   # entry id -> generator name

func _refresh_blackboard() -> void:
	if _blackboard == null or graph == null:
		return
	_blackboard.clear()
	_blackboard_names.clear()
	_blackboard.add_section(&"nodes", TTR("Nodes"), false)
	var names : Array = _nodes.keys()
	names.sort()
	var id : int = 0
	for n in names:
		var gen : MMGenBase = graph.get_node_or_null(NodePath(n))
		if gen == null:
			continue
		id += 1
		_blackboard_names[id] = n
		_blackboard.add_entry(&"nodes", id, "%s  (%s)" % [gen.get_type_name(), n], null, gen.get_description(), false, gen.can_be_deleted())
	_blackboard.finish_update()

func _blackboard_entry_selected(_section : StringName, id : int) -> void:
	var node : GraphNode = _nodes.get(_blackboard_names.get(id, ""))
	if node == null:
		return
	_edit.set_selected(node)
	_node_selected(node)
	_edit.scroll_offset = (node.position_offset + node.size * 0.5) * _edit.zoom - _edit.size * 0.5

func _blackboard_entry_removed(_section : StringName, id : int) -> void:
	if _blackboard_names.has(id):
		_delete_nodes_request([StringName(_blackboard_names[id])] as Array[StringName])

func _make_inspector(parent : Control) -> void:
	if ClassDB.class_exists("GraphInspector"):
		_inspector = ClassDB.instantiate("GraphInspector")
		_inspector_is_shared = true
	elif ClassDB.class_exists("EditorInspector"):
		_inspector = ClassDB.instantiate("EditorInspector")
		_inspector.size_flags_vertical = Control.SIZE_EXPAND_FILL
		_inspector.follow_focus = true
	if _inspector != null:
		_inspector.size_flags_vertical = Control.SIZE_EXPAND_FILL
		if parent != null:
			parent.add_child(_inspector)

func _make_popup() -> void:
	if ClassDB.class_exists("GraphSearchPopup"):
		_popup = ClassDB.instantiate("GraphSearchPopup")
	else:
		_popup = TextureGraphSearchPopup.new()
	add_child(_popup)
	for i in _catalog.size():
		var e : Dictionary = _catalog[i]
		var key : String = (e.category + "/" + e.name) if e.category != "" else e.name
		var description : String = _entry_description(e)
		if _aliases.has(key):
			description += (" " if description != "" else "") + str(_aliases[key])
		_popup.add_entry(i, e.name, e.category, description)
	_popup.entry_chosen.connect(_entry_chosen)
	_popup.canceled.connect(func(): _pending_link = {})

func _entry_description(entry : Dictionary) -> String:
	if entry.has("description"):
		return entry.description
	var data = mm_loader.get_predefined(entry.type)
	var model : Dictionary = data.get("shader_model", data) if data is Dictionary else {}
	var parts : PackedStringArray = PackedStringArray()
	for k in ["shortdesc", "longdesc"]:
		if model.get(k, "") != "":
			parts.push_back(model[k])
	entry.description = " ".join(parts)
	return entry.description

# ---- undo and redo ----
# Every change is one step of the editor's undo manager (the same history as Edit > Undo). Structure
# changes (add, delete, connect, paste ...) store the whole graph before and after: a graph is a few
# kilobytes, so undo is exact for everything. Moving nodes and changing a parameter are cheaper steps.

func _ur() -> EditorUndoRedoManager:
	return EditorInterface.get_editor_undo_redo() if Engine.is_editor_hint() else null

func _history() -> UndoRedo:
	var ur : EditorUndoRedoManager = _ur()
	return ur.get_history_undo_redo(ur.get_object_history_id(self)) if ur != null else null

func undo() -> void:
	var h : UndoRedo = _history()
	if h != null and h.has_undo():
		h.undo()
		_update_undo_buttons()

func redo() -> void:
	var h : UndoRedo = _history()
	if h != null and h.has_redo():
		h.redo()
		_update_undo_buttons()

func _update_undo_buttons() -> void:
	var h : UndoRedo = _history()
	if _undo_button != null:
		_undo_button.disabled = h == null or not h.has_undo()
		_undo_button.tooltip_text = h.get_current_action_name() if h != null and h.has_undo() else ""
	if _redo_button != null:
		_redo_button.disabled = h == null or not h.has_redo()

## A copy of the whole graph. (serialize() hands out the live connection list, so copy deeply.)
func _snapshot() -> Dictionary:
	return graph.serialize().duplicate(true) if graph != null else {}

## Puts "the graph was [param before], now it is [param after]" on the undo stack (the change is already made).
func _record_structure(label : String, before : Dictionary) -> void:
	var ur : EditorUndoRedoManager = _ur()
	if ur == null or graph == null or _loading:
		return
	var after : Dictionary = _snapshot()
	if after == before:
		return
	ur.create_action(label, UndoRedo.MERGE_DISABLE, self)
	ur.add_do_method(self, &"_restore_structure", _doc_id, after)
	ur.add_undo_method(self, &"_restore_structure", _doc_id, before)
	ur.commit_action(false)
	_update_undo_buttons()

func _record_positions(label : String, before : Dictionary, after : Dictionary) -> void:
	var ur : EditorUndoRedoManager = _ur()
	if ur == null or before == after or before.is_empty():
		return
	ur.create_action(label, UndoRedo.MERGE_DISABLE, self)
	ur.add_do_method(self, &"_apply_positions", _doc_id, after)
	ur.add_undo_method(self, &"_apply_positions", _doc_id, before)
	ur.commit_action(false)
	_update_undo_buttons()

func _on_param_changed(parameter : String, old_value : Variant, new_value : Variant, node_name : String) -> void:
	var ur : EditorUndoRedoManager = _ur()
	if ur == null:
		return
	# Steps with the same name merge: dragging a slider is one step.
	var what : String = node_name if node_name != "" else TTR("graph")
	var shown : String = _exposed_label(parameter) if node_name == "" else parameter
	ur.create_action(TTR("Change %s of %s") % [shown, what], UndoRedo.MERGE_ENDS, self)
	ur.add_do_method(self, &"_apply_param", _doc_id, node_name, parameter, new_value)
	ur.add_undo_method(self, &"_apply_param", _doc_id, node_name, parameter, old_value)
	ur.commit_action(false)
	_update_undo_buttons()

func _apply_param(doc : int, node_name : String, parameter : String, value : Variant) -> void:
	if doc != _doc_id or graph == null:
		return
	var gen : MMGenBase = graph if node_name == "" else graph.get_node_or_null(NodePath(node_name))
	if gen == null:
		return
	gen.set_parameter(parameter, MMType.deserialize_value(value))
	if _proxy != null and _proxy.generator == gen:
		_proxy.reload()
		if _inspector != null:
			if _inspector.has_method("refresh"):
				_inspector.refresh()
			else:
				_inspector.edit(_proxy)
	_mark_dirty()
	_request_previews()
	_update_undo_buttons()

func _apply_positions(doc : int, positions : Dictionary) -> void:
	if doc != _doc_id or graph == null:
		return
	for n in positions.keys():
		if _nodes.has(n):
			_nodes[n].position_offset = positions[n]
	_sync_rest_positions()
	_update_undo_buttons()

func _sync_rest_positions() -> void:
	_rest_positions.clear()
	for n in _nodes.keys():
		_rest_positions[n] = _nodes[n].position_offset

func _on_end_node_move() -> void:
	var before : Dictionary = {}
	var after : Dictionary = {}
	for n in _nodes.keys():
		var now : Vector2 = _nodes[n].position_offset
		if _rest_positions.has(n) and _rest_positions[n] != now:
			before[n] = _rest_positions[n]
			after[n] = now
	_record_positions(TTR("Move nodes"), before, after)
	_sync_rest_positions()

## Gives the graph the state of [param data] (undo and redo of structure changes). Several calls in a
## row are combined: only the last state matters, each snapshot is complete.
func _restore_structure(doc : int, data : Dictionary) -> void:
	if doc != _doc_id or graph == null:
		return
	_restore_queue.push_back(data)
	if _restoring:
		return
	_restoring = true
	while not _restore_queue.is_empty():
		var target : Dictionary = _restore_queue.back()
		_restore_queue.clear()
		var selected : Array = []
		for n in _nodes.keys():
			if _nodes[n].selected:
				selected.push_back(n)
		_loading = true
		await _clear_graph()
		var g = await mm_loader.create_gen(target.duplicate(true))
		if g == null:
			_loading = false
			_set_status(TTR("Cannot restore the graph."))
			continue
		_attach_graph(g)
		for n in selected:
			if _nodes.has(n):
				_nodes[n].selected = true
		_refresh_blackboard()
		_loading = false
		_mark_dirty()
		_request_previews()
	_restoring = false
	_update_undo_buttons()

# ---- files ----

func new_graph() -> void:
	await _discard()
	var g = await mm_loader.create_gen({ type = "graph", name = "graph", label = "Graph", nodes = [], connections = [] })
	if g == null:
		return
	await _set_graph(g, "")
	var output = await mm_loader.create_gen({ type = "material", name = "Material" })
	output.position = Vector2(500, 0)
	graph.add_generator(output)
	_add_graph_node(output)
	_mark_dirty()

func open_file(file : String) -> void:
	await _discard()
	_set_status(TTR("Loading %s ...") % file)
	var g = await mm_loader.load_gen(file)
	if g == null or not (g is MMGenGraph):
		_set_status(TTR("Cannot open %s as a texture graph.") % file)
		return
	await _set_graph(g, file)
	_set_status(TTR("%d nodes.") % _nodes.size())

func save() -> void:
	if graph == null:
		return
	if path == "":
		_save_as_dialog()
		return
	mm_loader.save_gen(path, graph)
	dirty = false
	_update_file_label()
	file_changed.emit(path, dirty)
	_set_status(TTR("Saved %s.") % path)

func _open_dialog() -> void:
	_dialog.file_mode = FileDialog.FILE_MODE_OPEN_FILE
	_dialog.title = TTR("Open texture graph")
	_dialog.popup_centered()

func _save_as_dialog() -> void:
	if graph == null:
		return
	_dialog.file_mode = FileDialog.FILE_MODE_SAVE_FILE
	_dialog.title = TTR("Save texture graph")
	_dialog.popup_centered()

func _dialog_file_selected(file : String) -> void:
	if _dialog.file_mode == FileDialog.FILE_MODE_OPEN_FILE:
		open_file(file)
	else:
		if file.get_extension() == "":
			file += ".ptex"
		path = file
		save()

func _discard() -> void:
	await _clear_graph()
	path = ""
	dirty = false

## Removes the node controls and the graph, keeps file name and state.
func _clear_graph() -> void:
	_preview_run += 1
	_show_properties(null, false)
	for n in _nodes.values():
		n.queue_free()
	_nodes.clear()
	_frames.clear()
	_frame_widgets.clear()
	_frame_edit_before = {}
	_previews.clear()
	_preview_textures.clear()
	_rest_positions.clear()
	_edit.clear_connections()
	if _blackboard != null:
		_blackboard.clear()
		_blackboard.finish_update()
	if graph != null:
		await TextureGraphs.wait_idle()
		graph.get_parent().remove_child(graph)   # frees the name "graph" at once for the next graph
		graph.queue_free()
		graph = null

var _arranged_once : bool = false

## Builds the node controls and wires for [param g] and makes it the current graph.
func _attach_graph(g : MMGenGraph) -> void:
	_loading = true
	graph = g
	mm_renderer.add_child(graph)
	for gen in graph.get_children():
		if gen is MMGenBase and _is_visible_generator(gen):
			_add_graph_node(gen)
	for c in graph.connections:
		if _nodes.has(c.from) and _nodes.has(c.to):
			_edit.connect_node(c.from, c.from_port, c.to, c.to_port)
	_attach_to_frames()
	_sync_rest_positions()
	_loading = false

func _set_graph(g : MMGenGraph, file : String) -> void:
	_arranged_once = false
	_doc_id += 1
	path = file
	_attach_graph(g)
	dirty = false
	_update_file_label()
	file_changed.emit(path, dirty)
	_request_previews()
	_refresh_blackboard()
	_update_undo_buttons()
	_frame_all.call_deferred()

## Puts the nodes in columns from the sources on the left to the Material on the right, so that
## none covers another. The column of a node is the longest chain of nodes in front of it.
func arrange_nodes(record : bool = true) -> void:
	if graph == null or _nodes.is_empty():
		return
	var before : Dictionary = {}
	for n in _nodes.keys():
		before[n] = _nodes[n].position_offset
	var incoming : Dictionary = {}
	for c in graph.connections:
		if _nodes.has(c.from) and _nodes.has(c.to):
			if not incoming.has(c.to):
				incoming[c.to] = []
			incoming[c.to].push_back(c.from)
	var column : Dictionary = {}
	var columns : Dictionary = {}
	for n in _nodes.keys():
		if _frames.has(n):
			continue   # groups and notes stay where they are
		var d : int = _column_of(n, incoming, column, 0)
		if not columns.has(d):
			columns[d] = []
		columns[d].push_back(n)
	var x : float = 0.0
	var keys : Array = columns.keys()
	keys.sort()
	for d in keys:
		var y : float = 0.0
		var widest : float = 0.0
		var names : Array = columns[d]
		names.sort_custom(func(a, b): return _nodes[a].position_offset.y < _nodes[b].position_offset.y)
		for n in names:
			var node : GraphNode = _nodes[n]
			node.position_offset = Vector2(x, y)
			y += node.size.y + 24.0
			widest = maxf(widest, node.size.x)
		x += widest + 60.0
	if record:
		var after : Dictionary = {}
		for n in _nodes.keys():
			after[n] = _nodes[n].position_offset
		_record_positions(TTR("Arrange nodes"), before, after)
	_sync_rest_positions()
	_frame_all.call_deferred()

func _column_of(n : String, incoming : Dictionary, column : Dictionary, guard : int) -> int:
	if column.has(n):
		return column[n]
	if guard > 200:
		return 0
	var best : int = 0
	for f in incoming.get(n, []):
		best = maxi(best, _column_of(String(f), incoming, column, guard + 1) + 1)
	column[n] = best
	return best

func _nodes_overlap() -> bool:
	var rects : Array[Rect2] = []
	for n in _nodes.keys():
		if not _frames.has(n):
			rects.push_back(Rect2(_nodes[n].position_offset, _nodes[n].size))
	for i in rects.size():
		for j in range(i + 1, rects.size()):
			if rects[i].intersects(rects[j]):
				return true
	return false

## Zooms and scrolls so that the whole graph is in view (after opening a file).
func _frame_all() -> void:
	if _nodes.is_empty() or not is_inside_tree():
		return
	await get_tree().process_frame
	await get_tree().process_frame
	if _nodes_overlap() and not _arranged_once:
		# Recipes from other tools place nodes for smaller pictures: lay them out again once.
		_arranged_once = true
		arrange_nodes(false)
		return
	var bounds : Rect2
	var first : bool = true
	for n in _nodes.values():
		var r : Rect2 = Rect2(n.position_offset, n.size)
		bounds = r if first else bounds.merge(r)
		first = false
	bounds = bounds.grow(24.0)
	bounds.position.y -= 40.0   # the zoom buttons of the GraphEdit sit in the top left corner
	bounds.size.y += 40.0
	# Keep the graph out from under the floating panels.
	var left_pad : float = 0.0
	var right_pad : float = 0.0
	if _panels_use_shared:
		if _blackboard_panel.visible and _blackboard_panel.position.x < _edit.size.x * 0.5:
			left_pad = _blackboard_panel.position.x + _blackboard_panel.size.x + 12.0
		if _inspector_panel.visible and _inspector_panel.position.x > _edit.size.x * 0.5:
			right_pad = _edit.size.x - _inspector_panel.position.x + 12.0
	var free_width : float = maxf(_edit.size.x - left_pad - right_pad, 200.0)
	var fit : float = minf(free_width / maxf(bounds.size.x, 1.0), _edit.size.y / maxf(bounds.size.y, 1.0))
	_edit.zoom = clampf(fit, 0.2, 1.0)
	_edit.scroll_offset = bounds.position * _edit.zoom - Vector2(left_pad, 0.0)

func _is_visible_generator(gen : MMGenBase) -> bool:
	# The parameter and input/output helpers of a graph are not nodes the user draws.
	return not (gen is MMGenIOs) and not (gen is MMGenRemote and gen.name == "gen_parameters")

# ---- nodes ----

func _add_graph_node(gen : MMGenBase) -> void:
	if gen is MMGenComment:
		_add_frame_node(gen)
		return
	var node : GraphNode = GraphNode.new()
	node.name = gen.name
	node.title = gen.get_type_name()
	node.tooltip_text = gen.get_description()
	node.position_offset = gen.position
	node.resizable = false
	var inputs : Array = gen.get_input_defs()
	var outputs : Array = gen.get_output_defs()
	var has_preview : bool = not outputs.is_empty() and not (gen is MMGenMaterial)
	var row : int = 0
	if has_preview:
		var holder : CenterContainer = CenterContainer.new()
		var rect : TextureRect = TextureRect.new()
		rect.custom_minimum_size = Vector2(_preview_size, _preview_size)
		rect.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
		rect.stretch_mode = TextureRect.STRETCH_SCALE
		rect.texture_filter = CanvasItem.TEXTURE_FILTER_LINEAR
		holder.add_child(rect)
		node.add_child(holder)
		node.set_slot(0, false, 0, Color.WHITE, false, 0, Color.WHITE)
		_previews[gen.name] = rect
		row = 1
	for i in maxi(inputs.size(), outputs.size()):
		var line : HBoxContainer = HBoxContainer.new()
		var left : Label = Label.new()
		left.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		var right : Label = Label.new()
		right.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
		var left_color : Color = Color.WHITE
		var right_color : Color = Color.WHITE
		if i < inputs.size():
			left.text = _port_label(inputs[i])
			left_color = PORT_COLORS.get(inputs[i].get("type", ""), Color.WHITE)
		if i < outputs.size():
			right.text = _port_label(outputs[i])
			right_color = PORT_COLORS.get(outputs[i].get("type", ""), Color.WHITE)
		line.add_child(left)
		line.add_child(right)
		node.add_child(line)
		node.set_slot(row + i, i < inputs.size(), 0, left_color, i < outputs.size(), 0, right_color)
	node.position_offset_changed.connect(func():
		gen.position = node.position_offset
		_mark_dirty())
	_edit.add_child(node)
	_nodes[gen.name] = node

func _port_label(def : Dictionary) -> String:
	for k in ["label", "shortdesc", "name"]:
		if def.get(k, "") != "":
			return str(def[k]).trim_suffix(":")
	return str(def.get("type", ""))

func _entry_chosen(id : int) -> void:
	if graph == null or id < 0 or id >= _catalog.size():
		_pending_link = {}
		return
	var entry : Dictionary = _catalog[id]
	var before : Dictionary = _snapshot()
	var data : Dictionary = { type = entry.type }
	if entry.has("parameters"):
		data.parameters = entry.parameters.duplicate(true)
	var gen = await mm_loader.create_gen(data)
	if gen == null:
		_set_status(TTR("Cannot create %s.") % entry.name)
		_pending_link = {}
		return
	gen.position = _add_position
	if not graph.add_generator(gen):
		gen.free()
		_set_status(TTR("The graph already has a %s.") % entry.name)
		_pending_link = {}
		return
	_add_graph_node(gen)
	_refresh_blackboard()
	if not _pending_link.is_empty() and not gen.get_input_defs().is_empty():
		_try_connect(_pending_link.from, _pending_link.port, gen.name, 0, false)
	_pending_link = {}
	_sync_rest_positions()
	_record_structure(TTR("Add %s") % entry.name, before)
	_mark_dirty()
	_request_previews()

## Adds the node of catalog type [param type] at [param at] (graph coordinates) and returns its name.
## The search popup, scripts and the self test all go through here.
func add_node_of_type(type : String, at : Vector2) -> String:
	for i in _catalog.size():
		if _catalog[i].type == type:
			_add_position = at
			var before : int = _nodes.size()
			await _entry_chosen(i)
			if _nodes.size() > before:
				return _nodes.keys()[_nodes.size() - 1]
			break
	return ""

## Connects output [param from_port] of one node to input [param to_port] of another (by node names).
func connect_nodes(from : String, from_port : int, to : String, to_port : int) -> void:
	_try_connect(StringName(from), from_port, StringName(to), to_port)

## Selects a node (shows its parameters) and returns the properties object of the inspector.
func select_node(node_name : String) -> TextureGraphNodeProxy:
	var node : GraphNode = _nodes.get(node_name)
	if node == null:
		return null
	_edit.set_selected(node)
	_node_selected(node)
	return _proxy

func _popup_at_mouse() -> void:
	_popup.popup_at(Vector2i(DisplayServer.mouse_get_position()))

func _add_from_button() -> void:
	if graph == null:
		return
	_add_position = (_edit.scroll_offset + _edit.size * 0.4) / _edit.zoom
	_popup_at_mouse()

## Ctrl+Z, Ctrl+Y and Ctrl+Shift+Z while the mouse is over the editor.
func _shortcut_input(event : InputEvent) -> void:
	if not is_visible_in_tree() or not get_global_rect().has_point(get_global_mouse_position()):
		return
	var focus : Control = get_viewport().gui_get_focus_owner()
	if focus is LineEdit or focus is TextEdit:
		return   # typing in a title or note: those keys belong to the text field
	if _handle_undo_key(event) or _handle_edit_key(event):
		get_viewport().set_input_as_handled()

## Returns true if [param event] was an undo or redo key and was used.
func _handle_undo_key(event : InputEvent) -> bool:
	if not (event is InputEventKey) or not event.pressed or event.echo or not event.is_command_or_control_pressed():
		return false
	if event.keycode == KEY_Z and not event.shift_pressed:
		undo()
		return true
	if event.keycode == KEY_Y or (event.keycode == KEY_Z and event.shift_pressed):
		redo()
		return true
	return false

## Ctrl+C, X, V, D, A and G. Delete is handled by the GraphEdit itself.
func _handle_edit_key(event : InputEvent) -> bool:
	if graph == null or not (event is InputEventKey) or not event.pressed or event.echo or not event.is_command_or_control_pressed():
		return false
	match event.keycode:
		KEY_C:
			return copy_selection()
		KEY_X:
			cut_selection()
			return true
		KEY_V:
			paste()
			return true
		KEY_D:
			duplicate_selection()
			return true
		KEY_A:
			select_all()
			return true
		KEY_G:
			group_selection()
			return true
	return false

## For tests: waits until an undo or redo has been applied.
func wait_for_restore() -> void:
	while _restoring or not _restore_queue.is_empty():
		await get_tree().process_frame

## Space opens the node search at the mouse, like in the Shader Graph editor.
func _edit_gui_input(event : InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo and event.keycode == KEY_SPACE and graph != null:
		_add_position = (_edit.scroll_offset + _edit.get_local_mouse_position()) / _edit.zoom
		_popup_at_mouse()
		_edit.accept_event()

func _popup_request(at : Vector2) -> void:
	if graph == null:
		return
	_add_position = (_edit.scroll_offset + at) / _edit.zoom
	_popup_at_mouse()

func _connection_to_empty(from : StringName, from_port : int, release : Vector2) -> void:
	if graph == null:
		return
	_pending_link = { from = from, port = from_port }
	_add_position = (_edit.scroll_offset + release) / _edit.zoom
	_popup_at_mouse()

func _delete_nodes_request(names : Array[StringName]) -> void:
	var before : Dictionary = _snapshot()
	for n in names:
		var gen : MMGenBase = graph.get_node_or_null(NodePath(n))
		if gen == null or not gen.can_be_deleted():
			continue
		for c in _edit.get_connection_list():
			if c.from_node == n or c.to_node == n:
				_edit.disconnect_node(c.from_node, c.from_port, c.to_node, c.to_port)
		graph.remove_generator(gen)
		_nodes[n].queue_free()
		_nodes.erase(n)
		_frames.erase(n)
		_frame_widgets.erase(n)
		_previews.erase(n)
		_preview_textures.erase(n)
	_show_properties(null)
	_refresh_blackboard()
	_sync_rest_positions()
	_record_structure(TTR("Delete nodes"), before)
	_mark_dirty()
	_request_previews()

# ---- copy, paste, duplicate, groups and notes ----

func _selected_names() -> Array:
	var names : Array = []
	for n in _nodes.keys():
		if _nodes[n].selected:
			names.push_back(n)
	return names

func _node_rect(n : String) -> Rect2:
	var node : GraphElement = _nodes[n]
	return Rect2(node.position_offset, node.size.max(node.get_combined_minimum_size()))

func _data_position(d : Dictionary) -> Vector2:
	var p : Dictionary = d.get("node_position", {})
	return Vector2(float(p.get("x", 0.0)), float(p.get("y", 0.0)))

## The selected nodes and the wires between them (not the Material output, which exists once).
func _selection_clip() -> Dictionary:
	if graph == null:
		return {}
	var names : Array = []
	for n in _selected_names():
		var gen : MMGenBase = graph.get_node_or_null(NodePath(n))
		if gen != null and gen.can_be_deleted():
			names.push_back(n)
	if names.is_empty():
		return {}
	var data : Dictionary = _snapshot()
	var nodes : Array = []
	for d in data.get("nodes", []):
		if names.has(d.get("name", "")):
			nodes.push_back(d)
	var wires : Array = []
	for c in data.get("connections", []):
		if names.has(c.get("from", "")) and names.has(c.get("to", "")):
			wires.push_back(c)
	return { tag = CLIPBOARD_TAG, nodes = nodes, connections = wires }

func _clip_top_left(clip : Dictionary) -> Vector2:
	var top_left : Vector2 = Vector2(INF, INF)
	for d in clip.get("nodes", []):
		top_left = top_left.min(_data_position(d))
	return top_left

## Copies the selected nodes (and the wires between them) to the clipboard. The text on the system
## clipboard is JSON, so it can also be pasted into another graph window.
func copy_selection() -> bool:
	var clip : Dictionary = _selection_clip()
	if clip.is_empty():
		return false
	_clipboard = clip
	DisplayServer.clipboard_set(JSON.stringify(clip))
	_set_status(TTR("Copied %d nodes.") % clip.nodes.size())
	return true

func cut_selection() -> void:
	if not copy_selection():
		return
	var names : Array[StringName] = []
	for n in _selection_clip().nodes:
		names.push_back(StringName(n.name))
	_delete_nodes_request(names)

func _read_clipboard() -> Dictionary:
	var text : String = DisplayServer.clipboard_get() if DisplayServer.has_feature(DisplayServer.FEATURE_CLIPBOARD) else ""
	if text.begins_with("{"):
		var parsed : Variant = JSON.parse_string(text)
		if parsed is Dictionary and parsed.get("tag", "") == CLIPBOARD_TAG:
			return parsed
	return _clipboard

## Pastes the clipboard with its top left corner at [param at] (graph coordinates; default: under the
## mouse, or the middle of the view). Returns the names of the new nodes, which are selected afterwards.
func paste(at : Variant = null) -> Array:
	var target : Vector2
	if at is Vector2:
		target = at
	elif _edit.get_global_rect().has_point(get_global_mouse_position()):
		target = (_edit.scroll_offset + _edit.get_local_mouse_position()) / _edit.zoom
	else:
		target = (_edit.scroll_offset + _edit.size * 0.4) / _edit.zoom
	return await _insert_nodes(_read_clipboard(), target, TTR("Paste nodes"))

## Copies the selection and puts the copy a little to the side (does not use the clipboard).
func duplicate_selection() -> Array:
	var clip : Dictionary = _selection_clip()
	if clip.is_empty():
		return []
	return await _insert_nodes(clip, _clip_top_left(clip) + Vector2(40, 40), TTR("Duplicate nodes"))

func _insert_nodes(clip : Dictionary, at : Vector2, label : String) -> Array:
	var created : Array = []
	if graph == null or clip.is_empty() or clip.get("tag", "") != CLIPBOARD_TAG:
		return created
	var before : Dictionary = _snapshot()
	var shift : Vector2 = at - _clip_top_left(clip)
	var renamed : Dictionary = {}
	for d in clip.get("nodes", []):
		var data : Dictionary = d.duplicate(true)
		var p : Vector2 = _data_position(d) + shift
		data.node_position = { x = p.x, y = p.y }
		var gen = await mm_loader.create_gen(data)
		if gen == null:
			continue
		gen.position = p
		if not graph.add_generator(gen):
			gen.free()
			continue
		renamed[d.get("name", "")] = gen.name
		_add_graph_node(gen)
		created.push_back(gen.name)
	for c in clip.get("connections", []):
		if renamed.has(c.get("from", "")) and renamed.has(c.get("to", "")):
			var from_gen : MMGenBase = graph.get_node_or_null(NodePath(renamed[c.from]))
			var to_gen : MMGenBase = graph.get_node_or_null(NodePath(renamed[c.to]))
			if from_gen != null and to_gen != null and graph.connect_children(from_gen, int(c.from_port), to_gen, int(c.to_port)):
				_edit.connect_node(renamed[c.from], int(c.from_port), renamed[c.to], int(c.to_port))
	if created.is_empty():
		return created
	for n in _nodes.keys():
		_nodes[n].selected = created.has(n)
	_attach_to_frames(created)
	_refresh_blackboard()
	_sync_rest_positions()
	_record_structure(label, before)
	_mark_dirty()
	_request_previews()
	return created

func select_all() -> void:
	for n in _nodes.keys():
		_nodes[n].selected = true

# A group or a note is a "comment" generator of Material Maker: title, text, colour and size, no ports.

func _add_frame_node(gen : MMGenComment) -> void:
	var frame : GraphFrame = GraphFrame.new()
	frame.name = gen.name
	frame.position_offset = gen.position
	frame.size = gen.size
	frame.resizable = true
	frame.autoshrink_enabled = false
	frame.autoshrink_margin = 0   # the group is as big as drawn, the engine does not add its own border
	frame.tint_color_enabled = true
	frame.tint_color = gen.color if gen.color is Color and gen.color != Color.BLACK else GROUP_COLOR
	# The title is a text field in the title bar that looks like a label.
	var title : LineEdit = LineEdit.new()
	title.text = gen.title
	title.placeholder_text = TTR("Title")
	title.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	title.custom_minimum_size = Vector2(120, 0)
	title.add_theme_stylebox_override("normal", StyleBoxEmpty.new())
	title.add_theme_stylebox_override("focus", StyleBoxFlat.new())
	frame.get_titlebar_hbox().add_child(title)
	var text : TextEdit = TextEdit.new()
	text.text = gen.text
	text.placeholder_text = TTR("Note")
	text.wrap_mode = TextEdit.LINE_WRAPPING_BOUNDARY
	text.size_flags_vertical = Control.SIZE_EXPAND_FILL
	text.custom_minimum_size = Vector2(0, 40)
	text.visible = gen.text != ""
	frame.add_child(text)
	# Title bar: colour and a button that shows or hides the note text.
	var color_button : ColorPickerButton = ColorPickerButton.new()
	color_button.color = frame.tint_color
	color_button.edit_alpha = true
	color_button.custom_minimum_size = Vector2(28, 0)
	color_button.tooltip_text = TTR("Colour")
	frame.get_titlebar_hbox().add_child(color_button)
	var note_button : Button = Button.new()
	note_button.text = TTR("Note")
	note_button.toggle_mode = true
	note_button.button_pressed = text.visible
	note_button.toggled.connect(func(on): text.visible = on)
	frame.get_titlebar_hbox().add_child(note_button)
	var name : String = gen.name
	for control in [title, text]:
		control.focus_entered.connect(func(): _frame_edit_before = _snapshot())
		control.focus_exited.connect(_commit_frame_edit.bind(TTR("Edit group or note")))
	title.text_changed.connect(func(t): _apply_frame_title(name, t))
	text.text_changed.connect(func(): _apply_frame_text(name, text.text))
	color_button.pressed.connect(func(): _frame_edit_before = _snapshot())
	color_button.color_changed.connect(func(c): _apply_frame_color(name, c))
	color_button.popup_closed.connect(_commit_frame_edit.bind(TTR("Change colour")))
	frame.resize_request.connect(func(new_size : Vector2):
		if _frame_edit_before.is_empty():
			_frame_edit_before = _snapshot()
		frame.size = new_size)
	frame.resize_end.connect(func(new_size : Vector2):
		_apply_frame_size(name, new_size)
		_commit_frame_edit(TTR("Resize group or note")))
	frame.position_offset_changed.connect(func():
		gen.position = frame.position_offset
		_mark_dirty())
	_edit.add_child(frame)
	_edit.move_child(frame, 0)   # behind the nodes
	_nodes[gen.name] = frame
	_frames[gen.name] = frame
	_frame_widgets[gen.name] = { title = title, text = text, color = color_button, note_button = note_button }

func _frame_gen(frame_name : String) -> MMGenComment:
	return graph.get_node_or_null(NodePath(frame_name)) as MMGenComment if graph != null else null

func _apply_frame_title(frame_name : String, value : String) -> void:
	var gen : MMGenComment = _frame_gen(frame_name)
	if gen == null:
		return
	gen.title = value
	if _frame_widgets[frame_name].title.text != value:
		_frame_widgets[frame_name].title.text = value
	_mark_dirty()

func _apply_frame_text(frame_name : String, value : String) -> void:
	var gen : MMGenComment = _frame_gen(frame_name)
	if gen == null:
		return
	gen.text = value
	if _frame_widgets[frame_name].text.text != value:
		_frame_widgets[frame_name].text.text = value
	_mark_dirty()

func _apply_frame_color(frame_name : String, value : Color) -> void:
	var gen : MMGenComment = _frame_gen(frame_name)
	if gen == null:
		return
	gen.color = value
	_frames[frame_name].tint_color = value
	_frame_widgets[frame_name].color.color = value
	_mark_dirty()

func _apply_frame_size(frame_name : String, value : Vector2) -> void:
	var gen : MMGenComment = _frame_gen(frame_name)
	if gen == null:
		return
	gen.size = value
	_frames[frame_name].size = value
	_mark_dirty()

## Puts the change made since [member _frame_edit_before] on the undo stack as one step.
func _commit_frame_edit(label : String) -> void:
	var before : Dictionary = _frame_edit_before
	_frame_edit_before = {}
	if not before.is_empty():
		_record_structure(label, before)

## For scripts and tests: every edit of a group or note as one recorded step.
func set_frame_title(frame_name : String, value : String) -> void:
	_frame_edit_before = _snapshot()
	_apply_frame_title(frame_name, value)
	_commit_frame_edit(TTR("Edit group or note"))

func set_frame_text(frame_name : String, value : String) -> void:
	_frame_edit_before = _snapshot()
	_apply_frame_text(frame_name, value)
	_commit_frame_edit(TTR("Edit group or note"))

func set_frame_color(frame_name : String, value : Color) -> void:
	_frame_edit_before = _snapshot()
	_apply_frame_color(frame_name, value)
	_commit_frame_edit(TTR("Change colour"))

func set_frame_size(frame_name : String, value : Vector2) -> void:
	_frame_edit_before = _snapshot()
	_apply_frame_size(frame_name, value)
	_commit_frame_edit(TTR("Resize group or note"))

func _create_frame(title : String, at : Vector2, size : Vector2, text : String, color : Color, label : String, members : Array = []) -> String:
	if graph == null:
		return ""
	var before : Dictionary = _snapshot()
	var gen = await mm_loader.create_gen({ type = "comment", title = title, text = text,
			size = { x = size.x, y = size.y }, color = MMType.serialize_value(color) })
	if gen == null:
		return ""
	gen.position = at
	if not graph.add_generator(gen):
		gen.free()
		return ""
	_add_graph_node(gen)
	# The engine fits a frame around the nodes in it (its title bar needs room): the step is recorded after that.
	for n in members:
		_edit.attach_graph_element_to_frame(n, gen.name)
	if not members.is_empty():
		await get_tree().process_frame
		await get_tree().process_frame
	_refresh_blackboard()
	_sync_rest_positions()
	_record_structure(label, before)
	_mark_dirty()
	return gen.name

## Draws a group around the selected nodes (Ctrl+G); moving the group moves them with it.
func group_selection(title : String = "") -> String:
	var members : Array = _selected_names().filter(func(n): return not _frames.has(n))
	if members.is_empty():
		return ""
	await get_tree().process_frame   # nodes that were just made need a frame to get their real size
	await get_tree().process_frame
	var bounds : Rect2 = _node_rect(members[0])
	for n in members:
		bounds = bounds.merge(_node_rect(n))
	bounds = bounds.grow_individual(24.0, 56.0, 24.0, 24.0)
	var frame_name : String = await _create_frame(title if title != "" else TTR("Group"), bounds.position, bounds.size, "", GROUP_COLOR, TTR("Group nodes"), members)
	if frame_name != "":
		for n in _nodes.keys():
			_nodes[n].selected = n == frame_name
	return frame_name

## A note with free text at [param at] (graph coordinates).
func add_note(at : Variant = null) -> String:
	var target : Vector2 = at if at is Vector2 else (_edit.scroll_offset + _edit.size * 0.4) / _edit.zoom
	var note_name : String = await _create_frame(TTR("Note"), target, Vector2(260, 150), "", NOTE_COLOR, TTR("Add note"))
	if note_name != "":
		_frame_widgets[note_name].text.visible = true
		_frame_widgets[note_name].note_button.button_pressed = true
	return note_name

## Frames hold the nodes that lie completely inside them, so that moving a frame moves its content.
func _attach_to_frames(only : Array = []) -> void:
	for f in _frames.keys():
		var frame_rect : Rect2 = _node_rect(f)
		for n in (only if not only.is_empty() else _nodes.keys()):
			if n == f or not _nodes.has(n) or _frames.has(n):
				continue
			if frame_rect.encloses(_node_rect(n)):
				_edit.attach_graph_element_to_frame(n, f)

# ---- graph parameters: what the game may change ----

## The "Parameters" generator of the graph (Material Maker's gen_parameters), or null.
func _graph_remote() -> MMGenRemote:
	return graph.get_node_or_null(NodePath("gen_parameters")) as MMGenRemote if graph != null else null

## The same, made when the graph has none yet.
func _ensure_graph_remote() -> MMGenRemote:
	var remote : MMGenRemote = _graph_remote()
	if remote == null and graph != null:
		remote = await mm_loader.create_gen({ type = "remote", name = "gen_parameters", widgets = [] })
		if remote != null:
			remote.position = Vector2(0, -300)
			graph.add_generator(remote)
	return remote

## The exposed parameters: [ { name (widget), label, node, parameter } ].
func exposed_parameters() -> Array:
	var list : Array = []
	var remote : MMGenRemote = _graph_remote()
	if remote == null:
		return list
	for w in remote.widgets:
		if w.get("type", "") != "linked_control" or w.get("linked_widgets", []).is_empty():
			continue
		list.push_back({ name = w.name, label = w.get("label", w.name), node = w.linked_widgets[0].node, parameter = w.linked_widgets[0].widget })
	return list

func _exposed_label(widget_name : String) -> String:
	for e in exposed_parameters():
		if e.name == widget_name:
			return e.label
	return widget_name

func _exposable_defs(gen : MMGenBase) -> Array:
	var defs : Array = []
	if gen == null or gen is MMGenComment or gen is MMGenRemote:
		return defs
	for d in gen.get_parameter_defs():
		if EXPOSABLE_TYPES.has(d.get("type", "")):
			defs.push_back(d)
	return defs

## Lets the game change [param parameter] of node [param node_name]. The game uses the label:
## TextureGraph.parameters = { "Rust": 0.7 }. Returns the widget name, or "" if it was not possible.
func expose_parameter(node_name : String, parameter : String, label : String = "") -> String:
	var gen : MMGenBase = graph.get_node_or_null(NodePath(node_name)) if graph != null else null
	var def : Dictionary = gen.get_parameter_def(parameter) if gen != null else {}
	if def.is_empty() or not EXPOSABLE_TYPES.has(def.get("type", "")):
		_set_status(TTR("This parameter cannot be exposed."))
		return ""
	for e in exposed_parameters():
		if e.node == node_name and e.parameter == parameter:
			_set_status(TTR("This parameter is exposed already."))
			return ""
	var before : Dictionary = _snapshot()
	var remote : MMGenRemote = await _ensure_graph_remote()
	if remote == null:
		return ""
	if label.strip_edges() == "":
		label = String(def.get("label", parameter))
	var unique : String = label
	var n : int = 1
	while not _label_free(unique):
		n += 1
		unique = "%s %d" % [label, n]
	if not gen.parameters.has(parameter) and def.has("default"):
		gen.parameters[parameter] = MMType.deserialize_value(def.default)
	var widget : String = remote.create_linked_control(unique)
	remote.link_parameter(widget, gen, parameter)
	_record_structure(TTR("Expose %s") % unique, before)
	_mark_dirty()
	_after_exposed_changed()
	return widget

func _label_free(label : String) -> bool:
	for e in exposed_parameters():
		if e.label == label:
			return false
	return true

func unexpose_parameter(widget_name : String) -> void:
	var remote : MMGenRemote = _graph_remote()
	if remote == null or remote.get_widget(widget_name).is_empty():
		return
	var before : Dictionary = _snapshot()
	var label : String = _exposed_label(widget_name)
	remote.remove_parameter(widget_name)
	graph.parameters.erase(widget_name)
	_record_structure(TTR("Remove %s") % label, before)
	_mark_dirty()
	_after_exposed_changed()

func _after_exposed_changed() -> void:
	if _proxy == null or _proxy.generator == graph:
		_show_properties(null)
	if _params_dialog != null and _params_dialog.visible:
		_refresh_params_dialog()

func _build_params_dialog() -> void:
	_params_dialog = AcceptDialog.new()
	_params_dialog.title = TTR("Graph parameters")
	_params_dialog.ok_button_text = TTR("Close")
	_params_dialog.min_size = Vector2i(520, 440)
	var box : VBoxContainer = VBoxContainer.new()
	var hint : Label = Label.new()
	hint.text = TTR("Exposed parameters can be changed from outside: in the game with TextureGraph.parameters (by label), and here in the Inspector when no node is selected.")
	hint.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	hint.custom_minimum_size = Vector2(480, 0)
	box.add_child(hint)
	_exposed_list = ItemList.new()
	_exposed_list.custom_minimum_size = Vector2(0, 140)
	_exposed_list.size_flags_vertical = Control.SIZE_EXPAND_FILL
	box.add_child(_exposed_list)
	var remove : Button = Button.new()
	remove.text = TTR("Remove selected")
	remove.pressed.connect(func():
		var picked : PackedInt32Array = _exposed_list.get_selected_items()
		if not picked.is_empty():
			unexpose_parameter(_expose_widget_names[picked[0]]))
	box.add_child(remove)
	box.add_child(HSeparator.new())
	var title : Label = Label.new()
	title.text = TTR("Expose a parameter")
	box.add_child(title)
	var grid : GridContainer = GridContainer.new()
	grid.columns = 2
	var node_label : Label = Label.new()
	node_label.text = TTR("Node")
	grid.add_child(node_label)
	_expose_node = OptionButton.new()
	_expose_node.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_expose_node.item_selected.connect(func(_i): _fill_expose_parameters())
	grid.add_child(_expose_node)
	var param_label : Label = Label.new()
	param_label.text = TTR("Parameter")
	grid.add_child(param_label)
	_expose_param = OptionButton.new()
	_expose_param.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_expose_param.item_selected.connect(func(i): _expose_label.text = _expose_param.get_item_text(i).get_slice("  (", 0))
	grid.add_child(_expose_param)
	var name_label : Label = Label.new()
	name_label.text = TTR("Label")
	grid.add_child(name_label)
	_expose_label = LineEdit.new()
	_expose_label.tooltip_text = TTR("The game finds the parameter by this name")
	grid.add_child(_expose_label)
	box.add_child(grid)
	var add : Button = Button.new()
	add.text = TTR("Expose")
	add.pressed.connect(func():
		var node_index : int = _expose_node.selected
		var param_index : int = _expose_param.selected
		if node_index >= 0 and param_index >= 0:
			expose_parameter(_expose_node.get_item_metadata(node_index), _expose_param_names[param_index], _expose_label.text))
	box.add_child(add)
	_params_dialog.add_child(box)
	add_child(_params_dialog)

func _open_params_dialog() -> void:
	if graph == null:
		return
	if _params_dialog == null:
		_build_params_dialog()
	_refresh_params_dialog()
	_params_dialog.popup_centered()

func _refresh_params_dialog() -> void:
	_exposed_list.clear()
	_expose_widget_names.clear()
	for e in exposed_parameters():
		_exposed_list.add_item("%s   (%s.%s)" % [e.label, e.node, e.parameter])
		_expose_widget_names.push_back(e.name)
	var selected_node : String = ""
	var picked : Array = _selected_names()
	if not picked.is_empty():
		selected_node = picked[0]
	_expose_node.clear()
	var names : Array = _nodes.keys()
	names.sort()
	for n in names:
		var gen : MMGenBase = graph.get_node_or_null(NodePath(n))
		if _exposable_defs(gen).is_empty():
			continue
		_expose_node.add_item("%s  (%s)" % [gen.get_type_name(), n])
		_expose_node.set_item_metadata(_expose_node.item_count - 1, n)
		if n == selected_node:
			_expose_node.select(_expose_node.item_count - 1)
	_fill_expose_parameters()

func _fill_expose_parameters() -> void:
	_expose_param.clear()
	_expose_param_names.clear()
	_expose_label.text = ""
	if _expose_node.item_count == 0 or _expose_node.selected < 0:
		return
	var gen : MMGenBase = graph.get_node_or_null(NodePath(_expose_node.get_item_metadata(_expose_node.selected)))
	for d in _exposable_defs(gen):
		_expose_param.add_item("%s  (%s)" % [d.get("label", d.name), d.name])
		_expose_param_names.push_back(d.name)
	if _expose_param.item_count > 0:
		_expose_param.select(0)
		_expose_label.text = _expose_param.get_item_text(0).get_slice("  (", 0)

# ---- wires ----

func _connection_request(from : StringName, from_port : int, to : StringName, to_port : int) -> void:
	_try_connect(from, from_port, to, to_port)

func _try_connect(from : StringName, from_port : int, to : StringName, to_port : int, record : bool = true) -> void:
	var before : Dictionary = _snapshot() if record else {}
	var from_gen : MMGenBase = graph.get_node_or_null(NodePath(from))
	var to_gen : MMGenBase = graph.get_node_or_null(NodePath(to))
	if from_gen == null or to_gen == null or from == to:
		return
	# One wire per input: the new one replaces the old.
	for c in _edit.get_connection_list():
		if c.to_node == to and c.to_port == to_port:
			graph.disconnect_children(graph.get_node(NodePath(c.from_node)), c.from_port, to_gen, to_port)
			_edit.disconnect_node(c.from_node, c.from_port, to, to_port)
	if graph.connect_children(from_gen, from_port, to_gen, to_port):
		_edit.connect_node(from, from_port, to, to_port)
		if record:
			_record_structure(TTR("Connect"), before)
		_mark_dirty()
		_request_previews()
	else:
		_set_status(TTR("These two ports cannot be connected (this would make a loop)."))

func _disconnection_request(from : StringName, from_port : int, to : StringName, to_port : int) -> void:
	var before : Dictionary = _snapshot()
	var from_gen : MMGenBase = graph.get_node_or_null(NodePath(from))
	var to_gen : MMGenBase = graph.get_node_or_null(NodePath(to))
	if from_gen != null and to_gen != null:
		graph.disconnect_children(from_gen, from_port, to_gen, to_port)
	_edit.disconnect_node(from, from_port, to, to_port)
	_record_structure(TTR("Disconnect"), before)
	_mark_dirty()
	_request_previews()

# ---- parameters ----

func _node_selected(node : Node) -> void:
	var gen : MMGenBase = graph.get_node_or_null(NodePath(node.name)) if graph != null else null
	_show_properties(null if gen is MMGenComment else gen)

func _set_params_place(in_dock : bool, remember : bool = true) -> void:
	_params_in_dock = in_dock
	if _params_option != null:
		_params_option.select(1 if in_dock else 0)
	if _inspector_panel != null:
		_inspector_panel.visible = not in_dock
	if _side != null:
		_side.visible = not in_dock
	if remember and Engine.is_editor_hint():
		EditorInterface.get_editor_settings().set_project_metadata("noa_textures", "params_in_dock", in_dock)
	var current : MMGenBase = null
	if _proxy != null:
		current = _proxy.generator
	_show_properties(current)

## The parameters of the dock inspector are ours only while it shows one of our proxies.
func _release_dock_inspector() -> void:
	if not Engine.is_editor_hint():
		return
	var edited : Object = EditorInterface.get_inspector().get_edited_object()
	if edited is TextureGraphNodeProxy:
		EditorInterface.inspect_object(null)

func _show_properties(gen : MMGenBase, show_graph : bool = true) -> void:
	# With nothing selected the Inspector shows the parameters the graph exposes to the game.
	var graph_params : bool = false
	if gen == null and show_graph and graph != null and not exposed_parameters().is_empty():
		gen = graph
		graph_params = true
	if _params_in_dock and gen == null:
		_release_dock_inspector()
	# The inspector must stop showing the old properties object before it is released.
	if _inspector != null and _proxy != null:
		if _inspector_is_shared:
			_inspector.clear("")
		else:
			_inspector.edit(null)
	_proxy = null
	if gen == null or _inspector == null:
		if _inspector_title != null:
			_inspector_title.text = TTR("Select a node to edit its parameters.")
		if _inspector != null:
			if _inspector_is_shared:
				_inspector.clear(TTR("Select a node to edit its parameters."))
			else:
				_inspector.edit(null)
		return
	_proxy = TextureGraphNodeProxy.new(gen, graph_params)
	_kept_proxies.push_back(_proxy)
	if _kept_proxies.size() > 8:
		_kept_proxies.pop_front()
	_proxy.edited.connect(func():
		_mark_dirty()
		_request_previews())
	_proxy.value_changed.connect(_on_param_changed.bind("" if graph_params else String(gen.name)))
	var title : String = TTR("Graph parameters") if graph_params else gen.get_type_name()
	var description : String = TTR("These can be changed from the game (TextureGraph.parameters).") if graph_params else gen.get_description()
	if _inspector_title != null:
		_inspector_title.text = title + ("\n" + description if description != "" else "")
	if _params_in_dock:
		EditorInterface.inspect_object(_proxy)
		return
	if _inspector_is_shared:
		_inspector.edit(_proxy, title, null, "", "")
	else:
		_inspector.edit(_proxy)

# ---- previews ----

func _request_previews() -> void:
	if _timer != null and not _loading:
		_timer.start()
		_request_material_preview()

## The big picture: the whole graph as it is now, rendered in the background.
func _request_material_preview() -> void:
	if _material_preview == null or graph == null or _loading or not _material_preview.is_visible_in_tree():
		return
	_material_preview.request_update(JSON.stringify(_snapshot()))

func _set_material_preview_visible(shown : bool) -> void:
	if _preview_panel != null:
		_preview_panel.visible = shown
	elif _material_preview != null:
		_material_preview.visible = shown
	if shown:
		_request_material_preview.call_deferred()

func _refresh_previews() -> void:
	if graph == null:
		return
	_preview_run += 1
	var run : int = _preview_run
	var size : int = _preview_size
	for name in _previews.keys():
		if run != _preview_run:
			return
		var rect : TextureRect = _previews.get(name)
		var gen : MMGenBase = graph.get_node_or_null(NodePath(name)) if graph != null else null
		if rect == null or gen == null or not is_instance_valid(rect):
			continue
		rect.custom_minimum_size = Vector2(size, size)
		var texture : MMTexture = await gen.render_output_to_texture(0, Vector2i(size, size))
		if run != _preview_run or graph == null:
			return
		if texture == null:
			continue
		var t : Texture2D = await texture.get_texture()
		if run != _preview_run or not is_instance_valid(rect):
			return
		_preview_textures[name] = texture
		rect.texture = t
	_set_status(TTR("%d nodes.") % _nodes.size())

# ---- small things ----

func _mark_dirty() -> void:
	if _loading or graph == null:
		return
	dirty = true
	_update_file_label()
	file_changed.emit(path, dirty)

func _update_file_label() -> void:
	if _file_label != null:
		_file_label.text = (path if path != "" else TTR("(not saved)")) + (" *" if dirty else "")

func _set_status(text : String) -> void:
	if _status != null:
		_status.text = text

## For the plugin's self test and for scripts: wait until the previews of the current graph are drawn.
func wait_for_previews() -> void:
	if _timer != null:
		_timer.stop()
	await _refresh_previews()
	await TextureGraphs.wait_idle()
