@tool
extends EditorPlugin
## Menue "Projekt > Werkzeuge > RPG-Maker-Projekt importieren..." mit einem kleinen Dialog.

const MENU_NAME := "RPG-Maker-Projekt importieren..."

var _dialog: ConfirmationDialog
var _src_edit: LineEdit
var _rtp_edit: LineEdit
var _main_scene: CheckBox
var _browse: FileDialog
var _browse_target: LineEdit
var _result: AcceptDialog

func _enter_tree() -> void:
	add_tool_menu_item(MENU_NAME, _open_dialog)
	_build_ui()

func _exit_tree() -> void:
	remove_tool_menu_item(MENU_NAME)
	for n in [_dialog, _browse, _result]:
		if n != null:
			n.queue_free()

func _build_ui() -> void:
	_dialog = ConfirmationDialog.new()
	_dialog.title = "RPG-Maker-Projekt importieren"
	_dialog.ok_button_text = "Importieren"
	_dialog.confirmed.connect(_run_import)
	var box := VBoxContainer.new()
	box.custom_minimum_size = Vector2(560, 0)
	var info := Label.new()
	info.text = "Waehle den editierbaren Projektordner (MV oder MZ) deiner eigenen RPG-Maker-Projekte.\nFertige, verschluesselte Spiele werden nicht entschluesselt."
	box.add_child(info)
	_src_edit = _add_row(box, "Projektordner")
	_rtp_edit = _add_row(box, "RTP-Ordner (optional)")
	_rtp_edit.tooltip_text = "Ordner mit den mitgelieferten Standard-Assets. Gleiche Dateien im Projekt werden uebersprungen."
	_main_scene = CheckBox.new()
	_main_scene.text = "Startkarte als Hauptszene setzen"
	box.add_child(_main_scene)
	var lic := Label.new()
	lic.text = RpgmLicense.NOTICE
	lic.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	lic.add_theme_font_size_override("font_size", 11)
	box.add_child(lic)
	_dialog.add_child(box)
	EditorInterface.get_base_control().add_child(_dialog)

	_browse = FileDialog.new()
	_browse.file_mode = FileDialog.FILE_MODE_OPEN_DIR
	_browse.access = FileDialog.ACCESS_FILESYSTEM
	_browse.dir_selected.connect(func(d: String) -> void: _browse_target.text = d)
	EditorInterface.get_base_control().add_child(_browse)

	_result = AcceptDialog.new()
	_result.title = "RPG-Maker-Import"
	EditorInterface.get_base_control().add_child(_result)

func _add_row(parent: Control, label: String) -> LineEdit:
	var row := HBoxContainer.new()
	var l := Label.new()
	l.text = label
	l.custom_minimum_size = Vector2(150, 0)
	row.add_child(l)
	var edit := LineEdit.new()
	edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	row.add_child(edit)
	var b := Button.new()
	b.text = "..."
	b.pressed.connect(func() -> void:
		_browse_target = edit
		_browse.popup_file_dialog())
	row.add_child(b)
	parent.add_child(row)
	return edit

func _open_dialog() -> void:
	_dialog.popup_centered()

func _run_import() -> void:
	var src := _src_edit.text.strip_edges()
	var name := src.get_file()
	var dst := "res://rpgmaker_import/%s" % name.validate_filename()
	var importer := RpgmImporter.new()
	var res := importer.import_project(src, dst, {
		"rtp_dir": _rtp_edit.text.strip_edges(),
		"set_main_scene": _main_scene.button_pressed,
	})
	EditorInterface.get_resource_filesystem().scan()
	var text: String = res.message
	if res.ok:
		text += "\nBericht: %s" % res.report
		if not importer.warnings.is_empty():
			text += "\n%d Warnungen, siehe Bericht." % importer.warnings.size()
	_result.dialog_text = text
	_result.popup_centered()
