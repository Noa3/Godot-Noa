class_name WindGlobals
extends RefCounted
## Publishes a [WindState] as global shader parameters, so every shader that includes
## wind_global.gdshaderinc reads the same wind. Also keeps the last state for CPU consumers.

const DIRECTION := &"wind_direction"
const STRENGTH := &"wind_strength"
const TIME := &"wind_time"
const TURBULENCE := &"wind_turbulence"
const GUST_WAVELENGTH := &"wind_gust_wavelength"
const GUST_SPEED := &"wind_gust_speed"
const GUSTINESS := &"wind_gustiness"

## The global parameters: name, RenderingServer type, project-settings type name, default.
const PARAMETERS := [
	[DIRECTION, RenderingServer.GLOBAL_VAR_TYPE_VEC3, "vec3", Vector3(1.0, 0.0, 0.2)],
	[STRENGTH, RenderingServer.GLOBAL_VAR_TYPE_FLOAT, "float", 1.0],
	[TIME, RenderingServer.GLOBAL_VAR_TYPE_FLOAT, "float", 0.0],
	[TURBULENCE, RenderingServer.GLOBAL_VAR_TYPE_FLOAT, "float", 0.6],
	[GUST_WAVELENGTH, RenderingServer.GLOBAL_VAR_TYPE_FLOAT, "float", 50.0],
	[GUST_SPEED, RenderingServer.GLOBAL_VAR_TYPE_FLOAT, "float", 4.0],
	[GUSTINESS, RenderingServer.GLOBAL_VAR_TYPE_FLOAT, "float", 0.45],
]

## The last published state and time, for CPU consumers (particles, audio, gameplay).
static var current := WindState.new()
static var time := 0.0


static var _declared := false


## Makes sure the global shader parameters exist in the running engine. Safe to call often.
## Parameters declared in the project settings (see [method declare_in_project_settings]) are
## loaded by the engine at startup, before any shader compiles; the others are added here.
static func declare() -> void:
	if _declared and not Engine.is_editor_hint():
		return
	_declared = true
	# The engine only allows listing the parameters in the editor, and refuses to add one twice.
	var existing: Array[StringName] = []
	if Engine.is_editor_hint():
		existing = RenderingServer.global_shader_parameter_get_list()
	for p in PARAMETERS:
		if existing.has(p[0]) or (not Engine.is_editor_hint() and ProjectSettings.has_setting(_setting_key(p[0]))):
			continue
		RenderingServer.global_shader_parameter_add(p[0], p[1], p[3])


## Writes the global shader parameters into the project settings (what the editor's
## Project Settings > Shader Globals tab does) and saves the project. Returns true when anything
## changed. Used by the plugin when it is enabled.
static func declare_in_project_settings() -> bool:
	var changed := false
	for p in PARAMETERS:
		var key := _setting_key(p[0])
		if not ProjectSettings.has_setting(key):
			ProjectSettings.set_setting(key, {"type": p[2], "value": p[3]})
			changed = true
	if changed:
		ProjectSettings.save()
	return changed


static func _setting_key(parameter: StringName) -> String:
	return "shader_globals/" + String(parameter)


## Sends [param state] and [param wind_time] to the shaders and remembers them.
static func publish(state: WindState, wind_time: float) -> void:
	current = state
	time = wind_time
	RenderingServer.global_shader_parameter_set(DIRECTION, state.direction3())
	RenderingServer.global_shader_parameter_set(STRENGTH, state.strength)
	# Not wrapped: a wrap would snap every phase at once. A float keeps about 4 ms of resolution
	# after 10 hours, far below anything the fastest flutter (about 2 Hz) can show.
	RenderingServer.global_shader_parameter_set(TIME, wind_time)
	RenderingServer.global_shader_parameter_set(TURBULENCE, state.turbulence)
	RenderingServer.global_shader_parameter_set(GUST_WAVELENGTH, state.gust_wavelength)
	RenderingServer.global_shader_parameter_set(GUST_SPEED, state.gust_speed)
	RenderingServer.global_shader_parameter_set(GUSTINESS, state.gustiness)


## Gust field (mean 1) at a world position for the last published wind: the CPU twin of
## wind_gust_field() in the shader.
static func gust_field(world_xz: Vector2) -> float:
	return WindModel.gust_field(current, time, world_xz)


## Whole-plant flow (x, z) at a world position: direction * strength * local gust. The CPU twin of
## wind_flow_at() in the shader.
static func flow_at(world_xz: Vector2) -> Vector2:
	return current.direction.normalized() * current.strength * gust_field(world_xz)
