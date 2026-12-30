@tool
extends EditorPlugin
## Adds the Test Runner panel at the bottom of the editor.

const Panel := preload("test_panel.gd")

var _panel: Control


func _enter_tree() -> void:
	_panel = Panel.new()
	_panel.name = "Test Runner"
	add_control_to_bottom_panel(_panel, "Test Runner")


func _exit_tree() -> void:
	if _panel:
		remove_control_from_bottom_panel(_panel)
		_panel.queue_free()
		_panel = null
