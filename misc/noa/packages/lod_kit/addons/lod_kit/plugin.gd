@tool
extends EditorPlugin
## Declares the global shader parameter lod_camera in the project settings when the plugin is
## enabled, so that the LOD shaders compile in the editor before a LodForest has run.


func _enable_plugin() -> void:
	if LodGlobals.declare_in_project_settings():
		print("LOD Kit: global shader parameter added to the project settings.")
	LodGlobals.declare()
