@tool
extends VBoxContainer
## The Test Runner panel: folder, filter, Run All / Run Failed / Stop, a tree of results.

var _dir_edit: LineEdit
var _filter_edit: LineEdit
var _tree: Tree
var _status: Label
var _runner: TestRunner
var _results: Array[Dictionary] = []
var _running := false
var _last_failed: PackedStringArray = PackedStringArray()


func _init() -> void:
	custom_minimum_size = Vector2(0, 220)
	var bar := HBoxContainer.new()
	add_child(bar)
	_dir_edit = LineEdit.new()
	_dir_edit.text = "res://tests"
	_dir_edit.tooltip_text = "Folder with the test scripts (test_*.gd or *_test.gd)"
	_dir_edit.custom_minimum_size.x = 220
	bar.add_child(_dir_edit)
	_filter_edit = LineEdit.new()
	_filter_edit.placeholder_text = "Filter"
	_filter_edit.custom_minimum_size.x = 140
	bar.add_child(_filter_edit)
	for entry in [["Run All", _run_all], ["Run Failed", _run_failed], ["Stop", _stop]]:
		var b := Button.new()
		b.text = entry[0]
		b.pressed.connect(entry[1])
		bar.add_child(b)
	_status = Label.new()
	bar.add_child(_status)
	_tree = Tree.new()
	_tree.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_tree.columns = 3
	_tree.set_column_expand(0, true)
	_tree.set_column_expand(1, false)
	_tree.set_column_custom_minimum_width(1, 70)
	_tree.set_column_expand(2, true)
	_tree.column_titles_visible = true
	_tree.set_column_title(0, "Test")
	_tree.set_column_title(1, "ms")
	_tree.set_column_title(2, "Result")
	_tree.hide_root = true
	add_child(_tree)


func _run_all() -> void:
	_start(_dir_edit.text, _filter_edit.text, PackedStringArray())


func _run_failed() -> void:
	if not _last_failed.is_empty():
		_start(_dir_edit.text, "", _last_failed)


func _stop() -> void:
	if _runner:
		_runner.stop()


func _start(dir: String, filter: String, only: PackedStringArray) -> void:
	if _running:
		return
	_running = true
	_tree.clear()
	_tree.create_item()
	_results.clear()
	_runner = TestRunner.new()
	_runner.name_filter = filter
	_runner.test_finished.connect(_on_result)
	_status.text = " running..."
	var res: Array[Dictionary] = []
	if only.is_empty():
		res = await _runner.run_directory(dir, self)
	else:
		for path in only:
			res.append_array(await _runner.run_script(path, self))
	_running = false
	var s := TestRunner.summary(_results)
	_status.text = " %d tests: %d passed, %d failed, %d skipped" % [s["total"], s["passed"], s["failed"], s["skipped"]]
	_last_failed = PackedStringArray()
	for r in _results:
		if r["status"] == "failed" and not _last_failed.has(r["script"]):
			_last_failed.append(r["script"])


func _on_result(r: Dictionary) -> void:
	_results.append(r)
	var item := _tree.create_item(_tree.get_root())
	item.set_text(0, "%s.%s" % [r["class"], r["name"]])
	item.set_text(1, "%.1f" % r["ms"])
	item.set_text(2, String(r["status"]) if r["messages"].is_empty() else "%s: %s" % [r["status"], "; ".join(r["messages"])])
	var col := Color(0.4, 0.85, 0.45) if r["status"] == "passed" else (Color(0.95, 0.45, 0.4) if r["status"] == "failed" else Color(0.85, 0.8, 0.4))
	item.set_custom_color(2, col)
