@tool
extends EditorPlugin
## Declares the wind's global shader parameters in the project settings when the plugin is
## enabled, so that shaders that include wind_global.gdshaderinc compile in the editor before any
## WindSystem has run. Nothing else: the WindSystem node does the work.


func _enable_plugin() -> void:
	if WindGlobals.declare_in_project_settings():
		print("Wind Kit: global shader parameters added to the project settings.")
	WindGlobals.declare()
