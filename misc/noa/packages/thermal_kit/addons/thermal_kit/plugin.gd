@tool
extends EditorPlugin
## Adds the Thermal Kit's project settings when the plugin is enabled, so that they show up in
## Project Settings > General. Nothing else: the ThermalGovernor node does the work.


func _enable_plugin() -> void:
	ThermalGovernor.declare_project_settings()
	ProjectSettings.save()
