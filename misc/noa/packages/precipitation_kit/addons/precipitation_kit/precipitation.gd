class_name Precipitation
extends Node3D
## Falling rain and snow in a volume around the camera, and nowhere else: a few thousand GPU particles in a box that follows
## the camera, so the cost does not depend on the size of the world. Particles stay where they are in the world when the
## camera moves (rain does not stick to the lens); drops fade out at the edge of the volume and right in front of the eyes.
##
## Set [member rain] and [member snow] (0 to 1) directly, or call [method set_weather] to ease them in. With
## [member surface_weather] set (a SurfaceWeather node of the weather module) the ground gets wet and snowy by what has
## fallen, and dries or melts afterwards: see [PrecipitationState].
##
## [codeblock]
## var precipitation := Precipitation.new()
## add_child(precipitation)
## precipitation.surface_weather = $SurfaceWeather      # optional
## precipitation.set_weather(0.7, 0.0, 20.0)              # heavy rain, eased in over 20 s
## [/codeblock]

const RAIN_SHADER := preload("res://addons/precipitation_kit/rain_streak.gdshader")
const SNOW_SHADER := preload("res://addons/precipitation_kit/snow_flake.gdshader")

## Rain intensity, 0 to 1. Sets how many of the drops are shown and how strong they are.
@export_range(0.0, 1.0, 0.01) var rain := 0.0:
	set(value):
		rain = clampf(value, 0.0, 1.0)
		_apply_intensity()
## Snow intensity, 0 to 1.
@export_range(0.0, 1.0, 0.01) var snow := 0.0:
	set(value):
		snow = clampf(value, 0.0, 1.0)
		_apply_intensity()
## Horizontal radius of the volume around the camera, in metres. Drops are gone before its edge.
@export_range(4.0, 60.0, 0.5, "suffix:m") var radius := 12.0:
	set(value):
		radius = value
		_rebuild()
## Height of the volume above the camera, in metres.
@export_range(4.0, 60.0, 0.5, "suffix:m") var height := 14.0:
	set(value):
		height = value
		_rebuild()
## Number of rain drops in the volume at intensity 1. The default is a few thousand, which is plenty at 12 m radius.
@export_range(100, 20000, 100) var max_rain_particles := 2500:
	set(value):
		max_rain_particles = value
		_rebuild()
## Number of snowflakes in the volume at intensity 1.
@export_range(50, 20000, 50) var max_snow_particles := 1800:
	set(value):
		max_snow_particles = value
		_rebuild()
## Fall speed of rain, m/s (real drops 6 to 9 m/s; faster looks better at a short volume).
@export_range(5.0, 40.0, 0.5, "suffix:m/s") var rain_speed := 20.0:
	set(value):
		rain_speed = value
		_rebuild()
## Fall speed of snow, m/s.
@export_range(0.3, 6.0, 0.1, "suffix:m/s") var snow_speed := 1.3:
	set(value):
		snow_speed = value
		_rebuild()
## Wind, metres per second in the world (x, z). Rain leans, snow drifts. Set it from your wind, for example
## [code]precipitation.wind = WindGlobals.flow_at(Vector2(camera.x, camera.z))[/code] with the Wind Kit.
@export var wind := Vector2.ZERO:
	set(value):
		wind = value
		_rebuild()
@export var rain_color := Color(0.78, 0.84, 0.92):
	set(value):
		rain_color = value
		if _rain_material:
			_rain_material.set_shader_parameter("streak_color", value)
@export var snow_color := Color(0.95, 0.96, 0.98):
	set(value):
		snow_color = value
		if _snow_material:
			_snow_material.set_shader_parameter("flake_color", value)
## The camera the volume follows. Empty = the current camera of the viewport.
@export var camera: Camera3D
## Optional SurfaceWeather node (weather module): wetness and snow follow what has fallen. See [PrecipitationState].
@export var surface_weather: Node
## Optional CloudLayer (atmosphere module): its [code]weather_boost[/code] follows the stronger of rain and snow, so the sky
## darkens while it falls.
@export var cloud_layer: Node
## Temperature in degrees Celsius for the snow cover model: snow settles below about 1 degree and melts above.
@export var temperature_c := 5.0
## What has fallen so far (wet ground, snow cover); drives [member surface_weather].
var state := PrecipitationState.new()

var _rain_particles: GPUParticles3D
var _snow_particles: GPUParticles3D
var _rain_material: ShaderMaterial
var _snow_material: ShaderMaterial
var _target_rain := 0.0
var _target_snow := 0.0
var _ease_rain := 0.0   # units per second
var _ease_snow := 0.0
var _link_timer := 0.0
var _last_camera_position := Vector3.INF


func _ready() -> void:
	_rebuild()


## Eases the intensities to the given values over [param seconds].
func set_weather(rain_target: float, snow_target: float, seconds := 10.0) -> void:
	_target_rain = clampf(rain_target, 0.0, 1.0)
	_target_snow = clampf(snow_target, 0.0, 1.0)
	if seconds <= 0.0:
		rain = _target_rain
		snow = _target_snow
		_ease_rain = 0.0
		_ease_snow = 0.0
		return
	_ease_rain = absf(_target_rain - rain) / seconds
	_ease_snow = absf(_target_snow - snow) / seconds


func _process(delta: float) -> void:
	if _ease_rain > 0.0:
		rain = move_toward(rain, _target_rain, _ease_rain * delta)
		if is_equal_approx(rain, _target_rain):
			_ease_rain = 0.0
	if _ease_snow > 0.0:
		snow = move_toward(snow, _target_snow, _ease_snow * delta)
		if is_equal_approx(snow, _target_snow):
			_ease_snow = 0.0
	var cam := camera if camera != null else get_viewport().get_camera_3d()
	if cam != null:
		var lean := Vector3(wind.x, 0.0, wind.y) * _lean_factor()
		var lifetime := height / rain_speed
		global_position = cam.global_position + Vector3(0.0, height, 0.0) - lean * lifetime * 0.5
		# after a teleport the old drops are left behind: start the volume over, filled from the first frame
		if _last_camera_position != Vector3.INF and cam.global_position.distance_to(_last_camera_position) > radius * 0.5:
			for child in get_children():
				if child is GPUParticles3D:
					child.restart()
		_last_camera_position = cam.global_position
	state.step(delta, rain, snow, temperature_c)
	if cloud_layer != null:
		cloud_layer.set("weather_boost", maxf(rain, snow))
	if surface_weather != null:
		_link_timer -= delta
		if _link_timer <= 0.0:
			_link_timer = 0.25
			surface_weather.set("wetness", state.wetness)
			surface_weather.set("snow", state.snow_cover)


func _lean_factor() -> float:
	return 0.55


func _apply_intensity() -> void:
	if _rain_particles != null:
		_rain_particles.emitting = rain > 0.001
		_rain_particles.amount_ratio = maxf(rain, 0.001)
		_rain_material.set_shader_parameter("strength", lerpf(0.18, 0.4, rain))
	if _snow_particles != null:
		_snow_particles.emitting = snow > 0.001
		_snow_particles.amount_ratio = maxf(snow, 0.001)


func _rebuild() -> void:
	if not is_inside_tree():
		return
	for child in get_children():
		if child is GPUParticles3D:
			remove_child(child)
			child.queue_free()
	var lean := Vector3(wind.x, 0.0, wind.y) * _lean_factor()
	# rain
	_rain_material = ShaderMaterial.new()
	_rain_material.shader = RAIN_SHADER
	_rain_material.set_shader_parameter("streak_color", rain_color)
	_rain_material.set_shader_parameter("fade_start", radius * 0.55)
	_rain_material.set_shader_parameter("fade_end", radius * 1.0)
	var streak := BoxMesh.new()
	streak.size = Vector3(0.012, 0.7, 0.012)
	streak.material = _rain_material
	var rain_velocity := Vector3(lean.x, -rain_speed, lean.z)
	_rain_particles = _make_particles("Rain", streak, rain_velocity, 3.0, max_rain_particles, (height + 3.0) / rain_speed * 1.02, false)
	# snow
	_snow_material = ShaderMaterial.new()
	_snow_material.shader = SNOW_SHADER
	_snow_material.set_shader_parameter("flake_color", snow_color)
	_snow_material.set_shader_parameter("fade_start", radius * 0.6)
	_snow_material.set_shader_parameter("fade_end", radius * 1.05)
	var flake := QuadMesh.new()
	flake.size = Vector2(0.09, 0.09)
	flake.material = _snow_material
	var snow_velocity := Vector3(wind.x * 0.8, -snow_speed, wind.y * 0.8)
	_snow_particles = _make_particles("Snow", flake, snow_velocity, 14.0, max_snow_particles, (height + 3.0) / snow_speed * 1.02, true)
	_apply_intensity()


func _make_particles(node_name: String, mesh: Mesh, velocity: Vector3, spread_degrees: float, count: int, lifetime: float, flutter: bool) -> GPUParticles3D:
	var particles := GPUParticles3D.new()
	particles.name = node_name
	var process := ParticleProcessMaterial.new()
	process.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_BOX
	process.emission_box_extents = Vector3(radius, 0.25, radius)
	var speed := velocity.length()
	process.direction = velocity / maxf(speed, 0.001)
	process.spread = spread_degrees
	process.initial_velocity_min = speed * 0.85
	process.initial_velocity_max = speed * 1.1
	process.gravity = Vector3.ZERO
	process.scale_min = 0.7
	process.scale_max = 1.3
	if not flutter:
		process.particle_flag_align_y = true   # the flutter of snow is in the shader (sway)
	particles.process_material = process
	particles.draw_pass_1 = mesh
	particles.amount = count
	particles.lifetime = lifetime
	particles.preprocess = lifetime
	particles.local_coords = false
	particles.explosiveness = 0.0
	particles.randomness = 1.0
	particles.visibility_aabb = AABB(Vector3(-radius - 4.0, -height - 4.0, -radius - 4.0), Vector3(radius * 2.0 + 8.0, height + 8.0, radius * 2.0 + 8.0))
	particles.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	particles.emitting = false
	add_child(particles)
	return particles
