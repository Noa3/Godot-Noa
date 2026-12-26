@tool
extends EditorPlugin
## Puppeteer. Registers the import of ".puppet" files (a dragged-in figure becomes a scene with a ready [PuppeteerFigure]),
## the Project > Tools entries that make a figure from a layered PSD or update it from a changed PSD, and the export
## filter that leaves the editor-only scripts out of exported games.

const _Importer := preload("res://addons/puppeteer/editor/figure_import_plugin.gd")
const _Tools := preload("res://addons/puppeteer/editor/psd_tools.gd")
const _Export := preload("res://addons/puppeteer/editor/export_filter.gd")

var _importer: EditorImportPlugin
var _export: EditorExportPlugin
var _tools: RefCounted


func _enter_tree() -> void:
	_importer = _Importer.new()
	add_import_plugin(_importer)
	_export = _Export.new()
	add_export_plugin(_export)
	_tools = _Tools.new()
	_tools.install(self)


func _exit_tree() -> void:
	if _tools != null:
		_tools.uninstall(self)
		_tools = null
	remove_import_plugin(_importer)
	remove_export_plugin(_export)
	_importer = null
	_export = null
