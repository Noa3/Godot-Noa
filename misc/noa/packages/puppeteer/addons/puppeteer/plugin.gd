@tool
extends EditorPlugin
## Puppeteer. Registers the import of ".puppet" files (a dragged-in figure becomes a scene with a ready [PuppeteerFigure]),
## the Studio (a main-screen tab to rig a figure), the Project > Tools entries that make a figure from a layered PSD or update it from a changed PSD, and the export
## filter that leaves the editor-only scripts out of exported games.

const _Importer := preload("res://addons/puppeteer/editor/figure_import_plugin.gd")
const _Tools := preload("res://addons/puppeteer/editor/psd_tools.gd")
const _Export := preload("res://addons/puppeteer/editor/export_filter.gd")

var _importer: EditorImportPlugin
var _export: EditorExportPlugin
var _tools: RefCounted
var _cubism: PuppeteerCubismTools
var _studio: PuppeteerStudio


func _enter_tree() -> void:
	_importer = _Importer.new()
	add_import_plugin(_importer)
	_export = _Export.new()
	add_export_plugin(_export)
	_tools = _Tools.new()
	_tools.install(self)
	_cubism = PuppeteerCubismTools.new()
	_cubism.install(self)
	_studio = PuppeteerStudio.new()
	_studio.visible = false
	EditorInterface.get_editor_main_screen().add_child(_studio)


func _exit_tree() -> void:
	if _studio != null:
		_studio.queue_free()
		_studio = null
	if _cubism != null:
		_cubism.uninstall(self)
		_cubism = null
	if _tools != null:
		_tools.uninstall(self)
		_tools = null
	remove_import_plugin(_importer)
	remove_export_plugin(_export)
	_importer = null
	_export = null


func _has_main_screen() -> bool:
	return true


func _make_visible(visible: bool) -> void:
	if _studio != null:
		_studio.visible = visible


func _get_plugin_name() -> String:
	return "Puppeteer"


func _get_plugin_icon() -> Texture2D:
	return load("res://addons/puppeteer/icons/puppeteer_figure.svg")
