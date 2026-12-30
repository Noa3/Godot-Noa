@tool
extends RefCounted
## The Project > Tools entries of Puppeteer: "Puppeteer: Figure from PSD..." and "Puppeteer: Update Figure from PSD...".

const _NEW := "Puppeteer: Figure from PSD..."
const _UPDATE := "Puppeteer: Update Figure from PSD..."

var _plugin: EditorPlugin
var _dialog: EditorFileDialog
var _mode := ""
var _report_dialog: AcceptDialog


func install(plugin: EditorPlugin) -> void:
	_plugin = plugin
	plugin.add_tool_menu_item(_NEW, _pick_psd)
	plugin.add_tool_menu_item(_UPDATE, _pick_puppet)


func uninstall(plugin: EditorPlugin) -> void:
	plugin.remove_tool_menu_item(_NEW)
	plugin.remove_tool_menu_item(_UPDATE)
	for d in [_dialog, _report_dialog]:
		if d != null and is_instance_valid(d):
			d.queue_free()


func _file_dialog(mode: String, title: String, filter: String) -> void:
	if _dialog == null or not is_instance_valid(_dialog):
		_dialog = EditorFileDialog.new()
		_dialog.access = EditorFileDialog.ACCESS_RESOURCES
		_dialog.file_mode = EditorFileDialog.FILE_MODE_OPEN_FILE
		_dialog.file_selected.connect(_on_file)
		EditorInterface.get_base_control().add_child(_dialog)
	_mode = mode
	_dialog.title = title
	_dialog.clear_filters()
	_dialog.add_filter(filter)
	_dialog.popup_file_dialog()


func _pick_psd() -> void:
	_file_dialog("new", "Choose the layered PSD", "*.psd ; Photoshop files")


func _pick_puppet() -> void:
	_file_dialog("update", "Choose the figure to update (its PSD is read again)", "*.puppet ; Puppeteer figures")


func _on_file(path: String) -> void:
	var report: Dictionary
	if _mode == "new":
		var target := path.get_basename() + ".puppet"
		report = PuppeteerRigBuilder.import_psd(path, target)
		report["target"] = target
	else:
		var doc: Variant = JSON.parse_string(FileAccess.get_file_as_string(path))
		var src: Dictionary = (doc as Dictionary).get("source", {}) if doc is Dictionary else {}
		if src.get("psd", "") == "":
			report = {"ok": false, "error": "This figure was not made from a PSD (no \"source\" in the file)."}
		else:
			var psd: String = src["psd"]
			if psd.is_relative_path():
				psd = path.get_base_dir().path_join(psd)
			report = PuppeteerRigBuilder.import_psd(psd, path)
			report["target"] = path
	EditorInterface.get_resource_filesystem().scan()
	_show_report(report)


func _show_report(report: Dictionary) -> void:
	if _report_dialog == null or not is_instance_valid(_report_dialog):
		_report_dialog = AcceptDialog.new()
		_report_dialog.title = "Puppeteer"
		EditorInterface.get_base_control().add_child(_report_dialog)
	_report_dialog.dialog_text = describe_report(report)
	_report_dialog.popup_centered(Vector2i(560, 360))


static func describe_report(report: Dictionary) -> String:
	if not report.get("ok", false):
		return "Could not import: %s" % report.get("error", "unknown error")
	var lines := PackedStringArray()
	lines.append("%s %s" % ["Created" if report["created"] else "Updated", report.get("target", "the figure")])
	lines.append("%d layers matched, %d new, %d gone, %d changed size, %d moved or renamed." % [
		report["kept"], report["added"].size(), report["removed"].size(), report["resized"].size(), report["moved"].size()])
	for key in ["added", "removed", "resized", "moved"]:
		var label: String = {"added": "New", "removed": "Gone (hidden, key shapes kept)", "resized": "New size (mesh rebuilt, vertex key shapes dropped)", "moved": "Moved or renamed (kept)"}[key]
		if not (report[key] as Array).is_empty():
			lines.append("%s: %s" % [label, ", ".join(PackedStringArray(report[key]))])
	for w in report["warnings"]:
		lines.append("Warning: %s" % w)
	return "\n".join(lines)
