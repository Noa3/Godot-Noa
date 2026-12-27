@tool
extends EditorPlugin
## Recorder Kit. Adds the autoload RecorderCLI, which starts a recording from command line arguments.

const _AUTOLOAD_NAME := "RecorderCLI"
const _AUTOLOAD_PATH := "res://addons/recorder_kit/recorder_cli.gd"


func _enable_plugin() -> void:
	add_autoload_singleton(_AUTOLOAD_NAME, _AUTOLOAD_PATH)


func _disable_plugin() -> void:
	remove_autoload_singleton(_AUTOLOAD_NAME)
