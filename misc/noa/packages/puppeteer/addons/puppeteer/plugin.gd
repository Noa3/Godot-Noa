@tool
extends EditorPlugin
## Puppeteer. Registers the import of ".puppet" files: a dragged-in figure becomes a scene with a ready
## [PuppeteerFigure] that can be dropped into the 2D editor.

const _Importer := preload("res://addons/puppeteer/puppeteer_import_plugin.gd")

var _importer: EditorImportPlugin


func _enter_tree() -> void:
	_importer = _Importer.new()
	add_import_plugin(_importer)


func _exit_tree() -> void:
	remove_import_plugin(_importer)
	_importer = null
