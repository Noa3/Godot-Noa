@tool
extends EditorPlugin
## Registers the cloth settings in the project settings (Noa > Cloth) when the plugin is enabled.
## The nodes work without the plugin; it only makes the settings visible in the editor.


func _enable_plugin() -> void:
	ClothSettings.register_project_settings()


func _enter_tree() -> void:
	ClothSettings.register_project_settings()
