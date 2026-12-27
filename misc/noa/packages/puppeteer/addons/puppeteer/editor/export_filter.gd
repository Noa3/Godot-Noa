@tool
extends EditorExportPlugin
## Keeps the editor-only parts of Puppeteer out of an exported game: the scripts under editor/, the agent skill under skills/, the plugin script and the
## demo figure generator. The runtime (figure node, backend, runtime, data) stays.


func _get_name() -> String:
	return "PuppeteerExportFilter"


func _export_file(path: String, _type: String, _features: PackedStringArray) -> void:
	if path.get_extension() == "puppet":
		_add_cubism_files(path)
	if path.begins_with("res://addons/puppeteer/editor/") or path.begins_with("res://addons/puppeteer/skills/") or path == "res://addons/puppeteer/plugin.gd" or path == "res://addons/puppeteer/demo/make_pomi.gd":
		skip()


## A figure played through Live2D Cubism needs the files of its model in the game, and they are not resources Godot exports by
## itself (.model3.json, .moc3, motions, physics): they are added from the model's own file list.
func _add_cubism_files(puppet_path: String) -> void:
	var json := JSON.new()
	if json.parse(FileAccess.get_file_as_string(puppet_path)) != OK or not (json.data is Dictionary):
		return
	var doc: Dictionary = json.data
	if String(doc.get("backend", "puppeteer")) != "cubism":
		return
	var model_path := PuppeteerCubismFiles.resolve_model_path(doc, puppet_path)
	var model := PuppeteerCubismFiles.read_model(model_path)
	if not model["ok"]:
		push_warning("Puppeteer: %s: %s" % [puppet_path, model["error"]])
		return
	for file in PuppeteerCubismFiles.data_files(model):
		if not file.is_empty():
			var full: String = (model["dir"] as String).path_join(file)
			if FileAccess.file_exists(full):
				add_file(full, FileAccess.get_file_as_bytes(full), false)
