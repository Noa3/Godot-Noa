@tool
extends EditorPlugin
## Editor side of the package: autoloads, inspector buttons and the export filter.
## Nothing in this file or in editor/ is used by a running game.

const AUTOLOADS : Dictionary = {
	"mm_logger": "res://addons/noa_textures/engine/logger.gd",
	"mm_io_types": "res://addons/noa_textures/engine/io_types.gd",
	"mm_loader": "res://addons/noa_textures/engine/loader.gd",
	"mm_deps": "res://addons/noa_textures/engine/dependencies.gd",
	"mm_renderer": "res://addons/noa_textures/engine/multi_renderer.gd",
	"mm_preprocessor": "res://addons/noa_textures/engine/preprocessor.gd",
	"TextureGraphs": "res://addons/noa_textures/runtime/texture_graphs.gd",
}

var _export_plugin : EditorExportPlugin
var _inspector_plugin : EditorInspectorPlugin

func _enable_plugin() -> void:
	for autoload_name in AUTOLOADS:
		add_autoload_singleton(autoload_name, AUTOLOADS[autoload_name])

func _disable_plugin() -> void:
	for autoload_name in AUTOLOADS:
		remove_autoload_singleton(autoload_name)

func _enter_tree() -> void:
	_export_plugin = preload("res://addons/noa_textures/editor/export_plugin.gd").new()
	add_export_plugin(_export_plugin)
	_inspector_plugin = preload("res://addons/noa_textures/editor/inspector_plugin.gd").new()
	add_inspector_plugin(_inspector_plugin)

func _exit_tree() -> void:
	remove_export_plugin(_export_plugin)
	remove_inspector_plugin(_inspector_plugin)
