@tool
class_name TextureGraphSearchPopup
extends PopupPanel
## Plain search popup for the node catalog: type, arrow keys, Enter. Used when the editor has no
## GraphSearchPopup (the shared popup of the Shader Graph editor); it offers the same calls.

signal entry_chosen(id : int)
signal canceled

var _search : LineEdit
var _tree : Tree
var _description : Label
var _entries : Array = []   # { id, name, category, description, keywords }
var _chosen : bool = false


func _init() -> void:
	var box : VBoxContainer = VBoxContainer.new()
	box.custom_minimum_size = Vector2(340, 380)
	add_child(box)
	_search = LineEdit.new()
	_search.placeholder_text = TTR("Search nodes...")
	_search.clear_button_enabled = true
	_search.text_changed.connect(func(_t): _rebuild())
	_search.gui_input.connect(_search_input)
	_search.text_submitted.connect(func(_t): _choose())
	box.add_child(_search)
	_tree = Tree.new()
	_tree.hide_root = true
	_tree.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_tree.item_activated.connect(_choose)
	_tree.item_selected.connect(_show_description)
	box.add_child(_tree)
	_description = Label.new()
	_description.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_description.custom_minimum_size.y = 40
	_description.modulate = Color(1, 1, 1, 0.7)
	box.add_child(_description)
	popup_hide.connect(func():
		if not _chosen:
			canceled.emit())

func TTR(text : String) -> String:
	return TranslationServer.translate(text)

func clear_entries() -> void:
	_entries.clear()

func add_entry(id : int, entry_name : String, category : String, description : String = "", _icon : Texture2D = null, _input_mask : int = 0, _output_mask : int = 0) -> void:
	_entries.push_back({ id = id, name = entry_name, category = category, description = description, keywords = description })

func set_type_filter(_input_mask : int, _output_mask : int) -> void:
	pass

func popup_at(position : Vector2i) -> void:
	_chosen = false
	_search.text = ""
	_rebuild()
	popup(Rect2i(position, Vector2i(360, 440)))
	_search.grab_focus()

func _score(entry : Dictionary, tokens : PackedStringArray) -> int:
	var score : int = 0
	var lname : String = entry.name.to_lower()
	var lcat : String = entry.category.to_lower()
	var lkeys : String = entry.keywords.to_lower()
	for t in tokens:
		if lname.begins_with(t):
			score += 100
		elif lname.contains(t):
			score += 60
		elif lcat.contains(t):
			score += 20
		elif lkeys.contains(t):
			score += 15
		else:
			return 0
	return score

func _rebuild() -> void:
	_tree.clear()
	var root : TreeItem = _tree.create_item()
	var tokens : PackedStringArray = _search.text.to_lower().split(" ", false)
	var matches : Array = []
	for e in _entries:
		var s : int = 1 if tokens.is_empty() else _score(e, tokens)
		if s > 0:
			matches.push_back([s, e])
	if tokens.is_empty():
		matches.sort_custom(func(a, b): return (a[1].category + a[1].name) < (b[1].category + b[1].name))
	else:
		matches.sort_custom(func(a, b): return a[0] > b[0] or (a[0] == b[0] and a[1].name < b[1].name))
	var first : TreeItem = null
	for m in matches:
		var item : TreeItem = _tree.create_item(root)
		item.set_text(0, m[1].name + ("   [" + m[1].category + "]" if m[1].category != "" else ""))
		item.set_metadata(0, m[1])
		if first == null:
			first = item
	if first != null:
		first.select(0)
		_show_description()
	else:
		_description.text = TTR("No matching node.")

## Same calls as the shared popup, for scripts and tests.
func set_search_text(text : String) -> void:
	_search.text = text
	_rebuild()

func get_result_ids() -> PackedInt32Array:
	var ids : PackedInt32Array = PackedInt32Array()
	var root : TreeItem = _tree.get_root()
	if root == null:
		return ids
	var item : TreeItem = root.get_first_child()
	while item != null:
		ids.push_back(int(item.get_metadata(0).id))
		item = item.get_next()
	return ids

func _show_description() -> void:
	var item : TreeItem = _tree.get_selected()
	_description.text = item.get_metadata(0).description if item != null else ""

func _search_input(event : InputEvent) -> void:
	if event is InputEventKey and event.pressed and (event.keycode == KEY_DOWN or event.keycode == KEY_UP):
		var item : TreeItem = _tree.get_selected()
		if item != null:
			var next : TreeItem = item.get_next() if event.keycode == KEY_DOWN else item.get_prev()
			if next != null:
				next.select(0)
				_tree.scroll_to_item(next)
				_show_description()
		_search.accept_event()

func _choose() -> void:
	var item : TreeItem = _tree.get_selected()
	if item == null:
		return
	_chosen = true
	var id : int = item.get_metadata(0).id
	hide()
	entry_chosen.emit(id)
