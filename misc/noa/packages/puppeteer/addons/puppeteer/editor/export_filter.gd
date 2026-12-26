@tool
extends EditorExportPlugin
## Keeps the editor-only parts of Puppeteer out of an exported game: the scripts under editor/, the plugin script and the
## demo figure generator. The runtime (figure node, backend, runtime, data) stays.


func _get_name() -> String:
	return "PuppeteerExportFilter"


func _export_file(path: String, _type: String, _features: PackedStringArray) -> void:
	if path.begins_with("res://addons/puppeteer/editor/") or path == "res://addons/puppeteer/plugin.gd" or path == "res://addons/puppeteer/demo/make_pomi.gd":
		skip()
