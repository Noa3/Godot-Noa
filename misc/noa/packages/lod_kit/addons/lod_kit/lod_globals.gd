class_name LodGlobals
extends RefCounted
## The global shader parameter [code]lod_camera[/code]: the position all LOD layers measure their
## distance from (the same for the detailed layer and the impostors, and also in shadow passes).
## [LodForest] updates it every frame; call [method set_camera] yourself if you draw without one.

const CAMERA := &"lod_camera"

static var _declared := false


## Makes sure the parameter exists. Declared in the project settings (the plugin does that) it exists
## before any shader compiles; otherwise it is added here.
static func declare() -> void:
	if _declared and not Engine.is_editor_hint():
		return
	_declared = true
	if Engine.is_editor_hint():
		if RenderingServer.global_shader_parameter_get_list().has(CAMERA):
			return
	elif ProjectSettings.has_setting("shader_globals/" + String(CAMERA)):
		return
	RenderingServer.global_shader_parameter_add(CAMERA, RenderingServer.GLOBAL_VAR_TYPE_VEC3, Vector3.ZERO)


## Writes the parameter into the project settings and saves the project. Returns true when it changed.
static func declare_in_project_settings() -> bool:
	var key := "shader_globals/" + String(CAMERA)
	if ProjectSettings.has_setting(key):
		return false
	ProjectSettings.set_setting(key, {"type": "vec3", "value": Vector3.ZERO})
	ProjectSettings.save()
	return true


static func set_camera(position: Vector3) -> void:
	RenderingServer.global_shader_parameter_set(CAMERA, position)
