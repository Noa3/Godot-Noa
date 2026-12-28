@tool
extends EditorPlugin

var dock: Node
var w: Window

func _enter_tree():
	get_tree().create_timer(6.0).timeout.connect(_run)

func _find(n: Node, cls: String) -> Node:
	if n.get_class() == cls:
		return n
	for c in n.get_children():
		var r := _find(c, cls)
		if r:
			return r
	return null

func _collect(n: Node, cls: String, out: Array) -> void:
	if n.get_class() == cls:
		out.append(n)
	for c in n.get_children():
		_collect(c, cls, out)

func _find_menu(n: Node) -> PopupMenu:
	if n is PopupMenu:
		for i in n.item_count:
			if n.get_item_text(i).begins_with("UI Builder"):
				return n
	for c in n.get_children(true):
		var r := _find_menu(c)
		if r:
			return r
	return null

func _item(item: TreeItem, text: String, nth := 0) -> TreeItem:
	var found := []
	var stack := [item]
	while not stack.is_empty():
		var it: TreeItem = stack.pop_back()
		if it.get_text(0).begins_with(text):
			found.append(it)
		var kids := it.get_children()
		kids.reverse()
		for k in kids:
			stack.append(k)
	# stack is depth first, but we want document order: collected in document order already
	return found[nth] if found.size() > nth else null

func _item_pos(tree: Tree, it: TreeItem, fy := 0.5) -> Vector2:
	var r := tree.get_item_area_rect(it, 0)
	return tree.get_global_rect().position + r.position + Vector2(r.size.x * 0.3, r.size.y * fy)

var last_pos := Vector2.ZERO
func _ev_motion(p: Vector2, mask: int) -> void:
	var m := InputEventMouseMotion.new()
	m.relative = p - last_pos
	last_pos = p
	m.position = p
	m.global_position = p
	m.button_mask = mask
	w.push_input(m)

func _xdo(args: Array) -> void:
	OS.execute("xdotool", args)

func _drag(from: Vector2, to: Vector2) -> void:
	var off := Vector2(w.position)
	var f := from + off
	var t := to + off
	_xdo(["mousemove", str(int(f.x)), str(int(f.y))])
	await get_tree().create_timer(0.2).timeout
	_xdo(["mousedown", "1"])
	await get_tree().create_timer(0.2).timeout
	for i in range(1, 13):
		var p := f.lerp(t, i / 12.0)
		_xdo(["mousemove", str(int(p.x)), str(int(p.y))])
		await get_tree().create_timer(0.08).timeout
	await get_tree().create_timer(0.3).timeout
	_xdo(["mouseup", "1"])
	await get_tree().create_timer(0.6).timeout

func _shot(name: String) -> void:
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path("user://shots"))
	await get_tree().create_timer(0.5).timeout
	dock.get_viewport().get_texture().get_image().save_png("user://shots/%s.png" % name)

func _run():
	var base := EditorInterface.get_base_control()
	var menu := _find_menu(base)
	for i in menu.item_count:
		if menu.get_item_text(i).begins_with("UI Builder"):
			menu.id_pressed.emit(menu.get_item_id(i))
	await get_tree().create_timer(1.0).timeout
	dock = _find(base, "UIBuilderDock")
	dock.float_window()
	await get_tree().create_timer(1.0).timeout
	w = dock.get_window()
	w.size = Vector2i(1700, 950)
	await get_tree().create_timer(0.5).timeout
	dock.open_asset("res://ui/main.uxml")
	await get_tree().create_timer(1.0).timeout
	var trees: Array = []
	_collect(base, "Tree", trees)
	var hier: Tree = null
	var lib: Tree = null
	for t in trees:
		if t.get_root() and t.get_root().get_text(0).ends_with(".uxml"):
			hier = t
		elif t.get_root() and t.get_root().get_first_child() and t.get_root().get_first_child().get_text(0) == "Containers":
			lib = t
	print("trees ", hier, " ", lib, " window pos ", w.position)
	var before: String = dock.get_uxml_text()
	_xdo(["mousemove", str(int(w.position.x) + 600), str(int(w.position.y) + 60)])
	_xdo(["click", "1"])
	await get_tree().create_timer(0.5).timeout

	# 1. library Label -> hierarchy, onto the container "row" (middle of the row)
	var row := _item(hier.get_root(), "VisualElement  .row")
	var lab := _item(lib.get_root(), "Label")
	await _drag(_item_pos(lib, lab), _item_pos(hier, row))
	var after1: String = dock.get_uxml_text()
	print("1 library->hierarchy changed: ", after1 != before)
	print(after1.get_slice("<ui:VisualElement class=\"row\">", 1).get_slice("</ui:VisualElement>", 0))
	await _shot("d1")

	# 2. library Button -> preview, dropped on the title label (not a container: goes to its parent)
	var ov: Control = _find(base, "UIBuilderOverlay")
	var target: Vector2 = ov.get_global_rect().position + ov.size * Vector2(0.12, 0.047)
	var btn := _item(lib.get_root(), "Button")
	await _drag(_item_pos(lib, btn), target)
	var after2: String = dock.get_uxml_text()
	print("2 library->preview changed: ", after2 != after1, " count Button: ", after2.count("<ui:Button") - after1.count("<ui:Button"))
	await _shot("d2")

	# 3. reparent: drag Label #status onto the container "row" (middle)
	var st := _item(hier.get_root(), "Label  #status")
	row = _item(hier.get_root(), "VisualElement  .row")
	await _drag(_item_pos(hier, st), _item_pos(hier, row))
	var after3: String = dock.get_uxml_text()
	print("3 reparent changed: ", after3 != after2)
	print(after3)
	await _shot("d3")

	# 4. reorder: drag Label #title below ScrollView (lower edge of the item)
	var ti := _item(hier.get_root(), "Label  #title")
	var sv := _item(hier.get_root(), "ScrollView")
	await _drag(_item_pos(hier, ti), _item_pos(hier, sv, 0.9))
	var after4: String = dock.get_uxml_text()
	print("4 reorder changed: ", after4 != after3)
	print(after4)
	await _shot("d4")
	get_tree().quit()
