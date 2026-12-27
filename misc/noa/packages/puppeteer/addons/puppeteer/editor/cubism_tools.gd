@tool
class_name PuppeteerCubismTools
extends RefCounted
## "Project > Tools > Puppeteer: Figure from Live2D Model...": makes a ".puppet" figure for a Live2D Cubism model that is
## played through the extension gd_cubism (see [PuppeteerCubismBackend]).
##
## Nothing of Live2D is copied, converted or downloaded. The developer gets a notice first (what Live2D's SDK is, that they
## download it themselves from Live2D after agreeing to Live2D's terms, what a release needs) and has to confirm it once.
## The notice gives no legal advice; it points to Live2D's own pages.

const MENU_ITEM := "Puppeteer: Figure from Live2D Model..."
const SETTING := "puppeteer/cubism/notice_confirmed"

const LINK_DOWNLOAD := "https://www.live2d.com/en/sdk/download/native/"
const LINK_LICENSE := "https://www.live2d.com/en/sdk/license/"
const LINK_EXPANDABLE := "https://www.live2d.com/en/sdk/license/expandable/"
const LINK_EXTENSION := "https://github.com/MizunagiKB/gd_cubism"

var _plugin: EditorPlugin
var _notice: ConfirmationDialog
var _file_dialog: EditorFileDialog
var _report_dialog: AcceptDialog


func install(plugin: EditorPlugin) -> void:
	_plugin = plugin
	plugin.add_tool_menu_item(MENU_ITEM, _start)


func uninstall(plugin: EditorPlugin) -> void:
	plugin.remove_tool_menu_item(MENU_ITEM)
	for d in [_notice, _file_dialog, _report_dialog]:
		if d != null and is_instance_valid(d):
			d.queue_free()


## The text of the notice (BBCode). A function of its own so tests and docs can read it.
static func notice_bbcode() -> String:
	var text := "\n".join([
		"[b]Live2D models play through Live2D's own software[/b]",
		"",
		"Puppeteer contains nothing of Live2D and does not convert Live2D files. A model is played by the community extension "
		+ "[url={extension}]gd_cubism[/url], which you build with the Cubism Core library from Live2D's SDK.",
		"",
		"• You download the SDK yourself from [url={download}]Live2D's download page[/url]. Downloading means agreeing to Live2D's "
		+ "Proprietary Software License and Open Software License. Puppeteer never downloads it and never agrees for you.",
		"• Developing and testing need no license from Live2D. Releasing a game with a Live2D model needs a Publication License "
		+ "(individuals and small-scale businesses can be exempt, [b]except Expandable Applications[/b]). Read "
		+ "[url={license}]Live2D's license page[/url] and [url={expandable}]what counts as an Expandable Application[/url]; "
		+ "this notice is not legal advice.",
		"• The SDK's sample models may not be passed on, also not in a public repository. Use models you may ship.",
		"",
		"Puppeteer's own figure system needs none of this.",
	])
	return text.format({"extension": LINK_EXTENSION, "download": LINK_DOWNLOAD, "license": LINK_LICENSE, "expandable": LINK_EXPANDABLE})


## Reads the model and writes "<name>.puppet" next to it (the figure stub: backend and model path). Returns
## {ok, error, puppet_path, report {lines[], missing[], extension_available}}.
static func make_puppet(model_path: String) -> Dictionary:
	var out := {"ok": false, "error": "", "puppet_path": "", "report": {"lines": [], "missing": [], "extension_available": PuppeteerCubismBackend.is_available()}}
	var model := PuppeteerCubismFiles.read_model(model_path)
	if not model["ok"]:
		out["error"] = model["error"]
		return out
	var target := model_path.get_basename().get_basename() + ".puppet"
	var doc := {"format": PuppeteerFigureData.FORMAT_NAME, "version": PuppeteerFigureData.FORMAT_VERSION, "backend": "cubism",
			"model": model_path.get_file()}
	var file := FileAccess.open(target, FileAccess.WRITE)
	if file == null:
		out["error"] = "Cannot write %s (error %d)." % [target, FileAccess.get_open_error()]
		return out
	file.store_string(JSON.stringify(doc, "\t") + "\n")
	file.close()
	out["ok"] = true
	out["puppet_path"] = target
	var motions := 0
	for group: String in model["motions"]:
		motions += (model["motions"][group] as Array).size()
	var lines: Array = out["report"]["lines"]
	lines.append("Model: %s (moc3 file %s)." % [model_path.get_file(), model["moc"]])
	lines.append("%d texture(s), %d expression(s), %d motion(s) in %d group(s), %d hit area(s)." % [(model["textures"] as Array).size(),
			(model["expressions"] as Array).size(), motions, (model["motions"] as Dictionary).size(), (model["hit_areas"] as Array).size()])
	lines.append("Sliders, parts and their names appear once the model is loaded in a scene; the .moc3 itself is not read here.")
	out["report"]["missing"] = model["missing"]
	if not (model["missing"] as Array).is_empty():
		lines.append("Files the model refers to are missing: %s." % ", ".join(PackedStringArray(model["missing"])))
	if not PuppeteerCubismBackend.is_available():
		lines.append(PuppeteerCubismBackend.missing_text())
	return out


## Text for the result window.
static func describe(result: Dictionary) -> String:
	if not result["ok"]:
		return result["error"]
	var lines := PackedStringArray(["Saved %s." % result["puppet_path"]])
	lines.append_array(PackedStringArray(result["report"]["lines"]))
	return "\n".join(lines)


func _start() -> void:
	var settings := EditorInterface.get_editor_settings()
	if settings.has_setting(SETTING) and bool(settings.get_setting(SETTING)):
		_pick_model()
		return
	if _notice == null or not is_instance_valid(_notice):
		_notice = ConfirmationDialog.new()
		_notice.title = "Live2D Cubism"
		_notice.ok_button_text = "I have read this"
		_notice.cancel_button_text = "Cancel"
		_notice.min_size = Vector2i(640, 380)
		var box := VBoxContainer.new()
		var text := RichTextLabel.new()
		text.bbcode_enabled = true
		text.fit_content = true
		text.custom_minimum_size = Vector2(600, 300)
		text.text = notice_bbcode()
		text.meta_clicked.connect(func(meta: Variant) -> void: OS.shell_open(String(meta)))
		box.add_child(text)
		_notice.add_child(box)
		_notice.confirmed.connect(func() -> void:
			EditorInterface.get_editor_settings().set_setting(SETTING, true)
			_pick_model())
		EditorInterface.get_base_control().add_child(_notice)
	_notice.popup_centered()


func _pick_model() -> void:
	if _file_dialog == null or not is_instance_valid(_file_dialog):
		_file_dialog = EditorFileDialog.new()
		_file_dialog.access = EditorFileDialog.ACCESS_RESOURCES
		_file_dialog.file_mode = EditorFileDialog.FILE_MODE_OPEN_FILE
		_file_dialog.title = "Choose the Live2D model (.model3.json)"
		_file_dialog.add_filter("*.model3.json ; Live2D Cubism models")
		_file_dialog.file_selected.connect(_on_model)
		EditorInterface.get_base_control().add_child(_file_dialog)
	_file_dialog.popup_file_dialog()


func _on_model(path: String) -> void:
	var result := make_puppet(path)
	if result["ok"]:
		EditorInterface.get_resource_filesystem().scan()
	if _report_dialog == null or not is_instance_valid(_report_dialog):
		_report_dialog = AcceptDialog.new()
		_report_dialog.title = "Live2D model"
		EditorInterface.get_base_control().add_child(_report_dialog)
	_report_dialog.dialog_text = describe(result)
	_report_dialog.popup_centered(Vector2i(640, 260))
