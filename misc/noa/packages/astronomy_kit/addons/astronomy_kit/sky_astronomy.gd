class_name SkyAstronomy
extends Node3D
## Puts the real sky over a place and a time into the sky you already have. It does not draw a sky of its own:
##  - the sun: the first [DirectionalLight3D] of the scene is turned to the sun, so the atmosphere (AtmosphereSkyMaterial) or
##    any other sky that follows its light shows dawn, noon and dusk for that date and place;
##  - the stars: the night sky of the sky material ([code]night_sky[/code] of AtmosphereSkyMaterial, or the panorama of a
##    PanoramaSkyMaterial) is filled with the catalogue stars, turned to the sidereal time of the place;
##  - the moon: a disc with the right phase and tilt, and optionally a second light (moonlight, weaker with the phase);
##  - the five bright planets as small points.
## Set the place with [member latitude_deg] and [member longitude_deg], the time with [member julian_day] (or [method set_utc],
## [method set_local_solar_time]), and let time run with [member time_scale].
##
## World frame: x = east, y = up, z = -north, turned about y by [member north_offset_deg].
##
## [codeblock]
## var sky := SkyAstronomy.new()
## sky.latitude_deg = 47.0
## sky.longitude_deg = 8.3
## sky.set_utc(2026, 6, 21, 4, 30, 0.0)      # morning of midsummer
## sky.time_scale = 600.0                     # ten sky minutes per second
## add_child(sky)                             # finds the sun light and the WorldEnvironment itself
## [/codeblock]

## Emitted after the sky was updated for a new time.
signal sky_updated

const MOON_SHADER := preload("res://addons/astronomy_kit/sky_moon.gdshader")
const GLOW_SHADER := preload("res://addons/astronomy_kit/sky_glow.gdshader")
const RESAMPLE_SHADER := preload("res://addons/astronomy_kit/star_resample.gdshader")
const PLANET_TINTS := [Color(0.85, 0.8, 0.75), Color(1.0, 0.97, 0.88), Color(1.0, 0.62, 0.45), Color(1.0, 0.93, 0.8), Color(0.98, 0.9, 0.7)]

## North is -Z turned about the up axis by this many degrees (positive turns -Z towards -X).
@export_range(-180.0, 180.0, 0.1, "suffix:°") var north_offset_deg := 0.0:
	set(value):
		north_offset_deg = value
		_dirty = true
@export_range(-90.0, 90.0, 0.01, "suffix:°") var latitude_deg := 47.0:
	set(value):
		latitude_deg = value
		_dirty = true
## East is positive.
@export_range(-180.0, 180.0, 0.01, "suffix:°") var longitude_deg := 8.0:
	set(value):
		longitude_deg = value
		_dirty = true
@export var height_m := 0.0:
	set(value):
		height_m = value
		_dirty = true
## Julian Day in UT. 2461212.0 is 2026-06-21 12:00 UT. See [method set_utc].
@export var julian_day := 2461212.0:
	set(value):
		julian_day = value
		_dirty = true
## Seconds of sky time per real second. 0 stops the time, 1 is real time, 3600 is an hour per second.
@export var time_scale := 0.0
## Lift the sun, moon and planets by the refraction of the air (about half a degree at the horizon).
@export var refraction := true:
	set(value):
		refraction = value
		_dirty = true

@export_group("Targets")
## The light that stands for the sun. Empty: the first DirectionalLight3D of the scene.
@export var sun_light: DirectionalLight3D
## Moonlight. Empty: none. It must come after the sun light in the tree, so the sky keeps taking the first one as the sun.
@export var moon_light: DirectionalLight3D
## Where the sky material is taken from. Empty: the first WorldEnvironment of the scene.
@export var world_environment: WorldEnvironment
## The camera the moon and planets follow (they sit far away in the direction of the sky). Empty: the current camera.
@export var camera: Camera3D

@export_group("Look")
## Light energy of the sun at full height. The sun is faded out over the horizon.
@export var sun_energy := 1.0
## Light energy of the full moon high in the sky.
@export var moon_energy := 0.12
@export var show_stars := true:
	set(value):
		show_stars = value
		_dirty = true
## Width of the star picture in pixels (the height is half): 2048 for mobile, 4096 default, 8192 for very sharp stars.
@export_range(1024, 8192, 1024) var star_texture_width := 4096
## Brightens or dims all stars.
@export_range(0.1, 4.0, 0.05) var star_gain := 1.0
@export var show_moon := true
## Makes the moon look bigger than the half degree it is. 1 is true to life.
@export_range(0.5, 8.0, 0.05) var moon_scale := 1.0
@export var moon_brightness := 1.3
@export var show_planets := true

## Turned sky textures of the stars, for skies that need to be given the texture by hand.
var star_texture: Texture2D
## The last computed positions (Dictionaries as returned by AstroCalc), for gameplay and a clock display.
var sun_state := {}
var moon_state := {}
var planet_states := []

var _dirty := true
var _star_source: ImageTexture
var _star_viewport: SubViewport
var _star_rect: ColorRect
var _star_material: ShaderMaterial
var _applied_star_basis := Basis()
var _star_basis_valid := false
var _moon_mesh: MeshInstance3D
var _moon_material: ShaderMaterial
var _planets: Array[MeshInstance3D] = []
var _planet_materials: Array[ShaderMaterial] = []
var _sun_world := Vector3.UP
var _moon_world := Vector3.UP
var _planet_world: Array[Vector3] = []
var _sky_material_target: Material


func _ready() -> void:
	_create_bodies()
	_find_targets()
	_update_sky()


func _process(delta: float) -> void:
	if time_scale != 0.0:
		julian_day += delta * time_scale / 86400.0
	if _dirty:
		_update_sky()
	_place_bodies()


# ---------------------------------------------------------------- time

## Sets the time from a calendar date and time in UT (Gregorian; see [method AstroCalc.julian_day] for the Julian calendar).
func set_utc(year: int, month: int, day: int, hour := 0, minute := 0, second := 0.0) -> void:
	julian_day = AstroCalc.julian_day(year, month, day, hour, minute, second)


## Sets the time of day by local mean solar time (12.0 = the sun is south at noon, apart from the equation of time), keeping the day.
func set_local_solar_time(hours: float) -> void:
	var local := julian_day + 0.5 + longitude_deg / 360.0
	var day := floorf(local)
	julian_day = day + hours / 24.0 - 0.5 - longitude_deg / 360.0


## Local mean solar time in hours (0 to 24).
func get_local_solar_time() -> float:
	var local := julian_day + 0.5 + longitude_deg / 360.0
	return (local - floorf(local)) * 24.0


## The time as a Dictionary (year, month, day, hour, minute, second) in UT.
func get_utc() -> Dictionary:
	return AstroCalc.calendar_date(julian_day)


# ---------------------------------------------------------------- directions

## Unit vector in the world towards the sun.
func get_sun_direction() -> Vector3:
	return _sun_world


## Unit vector in the world towards the moon.
func get_moon_direction() -> Vector3:
	return _moon_world


## Altitude of the sun above the horizon in degrees (geometric, no refraction).
func get_sun_altitude() -> float:
	return float(sun_state.get("alt_deg", 0.0))


## Where a compass direction lies in the world: 0 = north, 90 = east.
func compass_to_world(azimuth_deg: float) -> Vector3:
	return _yaw_basis() * AstroCalc.alt_az_to_world(0.0, azimuth_deg)


## Updates everything now (otherwise it happens in the next frame after a change).
func refresh() -> void:
	_update_sky()


# ---------------------------------------------------------------- internals

func _yaw_basis() -> Basis:
	return Basis(Vector3.UP, deg_to_rad(north_offset_deg))


func _find_targets() -> void:
	var tree := get_tree()
	if tree == null:
		return
	if sun_light == null:
		for node in tree.root.find_children("*", "DirectionalLight3D", true, false):
			if node != moon_light:
				sun_light = node
				break
	if world_environment == null:
		var found := tree.root.find_children("*", "WorldEnvironment", true, false)
		if not found.is_empty():
			world_environment = found[0]


func _sky_material() -> Material:
	if world_environment != null and world_environment.environment != null and world_environment.environment.sky != null:
		return world_environment.environment.sky.sky_material
	return null


func _create_bodies() -> void:
	_moon_material = ShaderMaterial.new()
	_moon_material.shader = MOON_SHADER
	_moon_mesh = _make_quad("Moon", _moon_material)
	for i in 5:
		var material := ShaderMaterial.new()
		material.shader = GLOW_SHADER
		material.set_shader_parameter("tint", PLANET_TINTS[i])
		_planet_materials.append(material)
		_planets.append(_make_quad("Planet%d" % i, material))
		_planet_world.append(Vector3.UP)


func _make_quad(node_name: String, material: Material) -> MeshInstance3D:
	var quad := QuadMesh.new()
	quad.size = Vector2.ONE
	quad.material = material
	var instance := MeshInstance3D.new()
	instance.name = node_name
	instance.mesh = quad
	instance.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	instance.extra_cull_margin = 16384.0
	instance.visible = false
	add_child(instance)
	return instance


## The direction in the world for a horizon position (alt, az in degrees), with refraction if wanted.
func _world_direction(alt_deg: float, az_deg: float) -> Vector3:
	var a := alt_deg
	if refraction:
		a += AstroCalc.refraction_deg(alt_deg)
	return (_yaw_basis() * AstroCalc.alt_az_to_world(a, az_deg)).normalized()


func _update_sky() -> void:
	_dirty = false
	if sun_light == null or world_environment == null:
		_find_targets()
	var frame := AstroCalc.SkyFrame.new(julian_day, latitude_deg, longitude_deg, height_m)
	sun_state = AstroCalc.sun(frame)
	moon_state = AstroCalc.moon(frame)
	planet_states = []
	for i in 5:
		planet_states.append(AstroCalc.planet(i, frame))
	_sun_world = _world_direction(sun_state["alt_deg"], sun_state["az_deg"])
	_moon_world = _world_direction(moon_state["alt_deg"], moon_state["az_deg"])
	for i in 5:
		_planet_world[i] = _world_direction(planet_states[i]["alt_deg"], planet_states[i]["az_deg"])
	var sun_alt: float = sun_state["alt_deg"]
	var night := smoothstep(2.0, -8.0, sun_alt)
	# the sun light
	if sun_light != null:
		_point_light_at(sun_light, _sun_world)
		sun_light.light_energy = sun_energy * smoothstep(-3.0, 2.0, sun_alt)
	# the moon light: weaker with the phase and low in the sky, off by day
	if moon_light != null:
		_point_light_at(moon_light, _moon_world)
		var phase_factor := pow(float(moon_state["illuminated_fraction"]), 1.5)
		moon_light.light_energy = moon_energy * phase_factor * smoothstep(-1.0, 6.0, float(moon_state["alt_deg"])) * night
	# the moon disc
	_moon_material.set_shader_parameter("sun_direction", _sun_world)
	_moon_material.set_shader_parameter("brightness", moon_brightness)
	_moon_material.set_shader_parameter("day_fade", 1.0 - night)
	_moon_mesh.visible = show_moon and float(moon_state["alt_deg"]) > -1.0
	# the planets: points that fade out in daylight
	for i in 5:
		var state: Dictionary = planet_states[i]
		var magnitude: float = state["magnitude"]
		var visible_alt := smoothstep(-1.0, 1.5, float(state["alt_deg"]))
		var strength := clampf(pow(2.512, (1.5 - magnitude) * 0.4), 0.2, 2.0) * night * visible_alt
		_planet_materials[i].set_shader_parameter("intensity", strength)
		_planets[i].visible = show_planets and strength > 0.01
	# the stars
	if show_stars:
		_update_stars(frame)
	sky_updated.emit()


func _point_light_at(light: DirectionalLight3D, towards: Vector3) -> void:
	# the local +Z axis of a light points at the sun (the light itself shines along -Z)
	var up := Vector3.UP if absf(towards.y) < 0.99 else Vector3.RIGHT
	light.global_basis = Basis.looking_at(-towards, up)


## The basis that turns a direction of the star sphere frame into a world direction (see [StarMap]) for this frame.
func _world_from_star_basis(frame: AstroCalc.SkyFrame) -> Basis:
	var columns: Array[Vector3] = []
	for axis in [Vector3.RIGHT, Vector3.UP, Vector3.BACK]:
		# star sphere frame -> equatorial J2000: (x, y, z) = (X, Z, -Y)  =>  X = x, Y = -z, Z = y
		var eq := PackedFloat64Array([axis.x, -axis.z, axis.y])
		var h := AstroCalc.mat_apply(frame.j2000_to_horizon, eq)
		columns.append(AstroCalc.horizon_to_world(h))
	return _yaw_basis() * Basis(columns[0], columns[1], columns[2])


func _update_stars(frame: AstroCalc.SkyFrame) -> void:
	if _star_viewport == null:
		_create_star_sky()
	var basis := _world_from_star_basis(frame)
	if _star_basis_valid:
		var difference := 0.0
		for i in 3:
			difference = maxf(difference, (basis[i] - _applied_star_basis[i]).length())
		if difference < 0.0002:   # about 0.01 degree: nothing to redraw
			return
	_applied_star_basis = basis
	_star_basis_valid = true
	_star_material.set_shader_parameter("sky_from_world", basis.inverse())
	_star_viewport.render_target_update_mode = SubViewport.UPDATE_ONCE


func _create_star_sky() -> void:
	var image := StarMap.bake(star_texture_width, 6.5, (julian_day - AstroCalc.J2000) / 365.25, star_gain)
	_star_source = ImageTexture.create_from_image(image)
	_star_material = ShaderMaterial.new()
	_star_material.shader = RESAMPLE_SHADER
	_star_material.set_shader_parameter("stars", _star_source)
	_star_material.set_shader_parameter("lod", 0.0)
	_star_viewport = SubViewport.new()
	_star_viewport.name = "StarSky"
	_star_viewport.size = Vector2i(star_texture_width, star_texture_width / 2)
	_star_viewport.disable_3d = true
	_star_viewport.transparent_bg = false
	_star_viewport.render_target_update_mode = SubViewport.UPDATE_ONCE
	_star_rect = ColorRect.new()
	_star_rect.size = Vector2(_star_viewport.size)
	_star_rect.material = _star_material
	_star_viewport.add_child(_star_rect)
	add_child(_star_viewport)
	star_texture = _star_viewport.get_texture()
	_assign_star_texture()


func _assign_star_texture() -> void:
	var material := _sky_material()
	if material == null or star_texture == null:
		return
	_sky_material_target = material
	if "night_sky" in material:
		material.set("night_sky", star_texture)
	elif material is PanoramaSkyMaterial:
		material.panorama = star_texture


func _place_bodies() -> void:
	var cam := camera if camera != null else get_viewport().get_camera_3d()
	if cam == null:
		return
	# a sky material assigned after the stars were made still gets them
	if star_texture != null and _sky_material() != _sky_material_target:
		_assign_star_texture()
	var distance := clampf(cam.far * 0.85, 100.0, 90000.0)
	var origin := cam.global_position
	if _moon_mesh.visible:
		_moon_mesh.global_position = origin + _moon_world * distance
		var size := 2.0 * distance * tan(deg_to_rad(float(moon_state["angular_diameter_deg"]) * 0.5)) * moon_scale
		_moon_mesh.scale = Vector3(size, size, 1.0)
	for i in 5:
		if _planets[i].visible:
			_planets[i].global_position = origin + _planet_world[i] * distance
			var magnitude: float = planet_states[i]["magnitude"]
			var angular := deg_to_rad(0.18 + 0.1 * clampf(2.0 - magnitude, 0.0, 4.0))
			var size := 2.0 * distance * tan(angular * 0.5) * 4.0
			_planets[i].scale = Vector3(size, size, 1.0)
