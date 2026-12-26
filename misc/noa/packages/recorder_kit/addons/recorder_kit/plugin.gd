@tool
extends EditorPlugin
## Recorder Kit. Adds the autoload RecorderCLI, which starts a recording from command line arguments, and the Recorder
## window (a dock that can float) for recording the game offline and the editor views live.

const _AUTOLOAD_NAME := "RecorderCLI"
const _AUTOLOAD_PATH := "res://addons/recorder_kit/recorder_cli.gd"

var _dock: RecorderDock


func _enable_plugin() -> void:
	add_autoload_singleton(_AUTOLOAD_NAME, _AUTOLOAD_PATH)


func _disable_plugin() -> void:
	remove_autoload_singleton(_AUTOLOAD_NAME)


func _enter_tree() -> void:
	_dock = RecorderDock.new()
	_dock.name = "Recorder"
	add_dock(_dock)


func _exit_tree() -> void:
	if _dock:
		remove_dock(_dock)
		_dock.queue_free()
		_dock = null
