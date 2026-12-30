@tool
extends EditorPlugin
## Registers the destruction settings in the project settings (Noa > Destruction) when the plugin is
## enabled. The nodes work without the plugin; it only makes the settings visible in the editor.


func _enable_plugin() -> void:
	DestructionSettings.register_project_settings()


func _enter_tree() -> void:
	DestructionSettings.register_project_settings()
