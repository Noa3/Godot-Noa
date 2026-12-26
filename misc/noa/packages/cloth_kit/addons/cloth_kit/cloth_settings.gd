class_name ClothSettings
extends RefCounted
## The settings that all cloth of the Cloth Kit share: quality level, how many cloths may be
## simulated at once, how far away they are simulated and where the wind comes from.
##
## The developer sets the defaults in the project settings (Noa > Cloth), the player can change the
## quality while the game runs: [code]ClothSettings.set_quality(ClothSettings.Quality.LOW)[/code].
## Cloth that follows the project quality is rebuilt at once.

## Quality level. It decides how fine the cloth mesh is and how many solver steps the physics
## engine takes per frame for it.
enum Quality { LOW, MEDIUM, HIGH, ULTRA }

const SETTING_QUALITY := "noa/cloth/quality"
const SETTING_MAX_ACTIVE := "noa/cloth/max_active"
const SETTING_SLEEP_DISTANCE := "noa/cloth/sleep_distance"
const SETTING_WIND_SCALE := "noa/cloth/wind_scale"

## Distance between two points of the cloth mesh in metres, per quality level.
const SPACING := [0.20, 0.12, 0.08, 0.05]
## Solver steps per physics frame, per quality level (the SoftBody3D simulation precision).
const PRECISION := [3, 5, 8, 12]
## Upper limit for the points of one cloth, per quality level.
const MAX_POINTS := [250, 600, 1200, 2400]

const WIND_KIT_SCRIPT := "res://addons/wind_kit/wind_globals.gd"

## Wind that the game sets by hand, in metres per second (direction and strength in one vector).
## It is added to the Wind Kit's wind when that is present.
static var manual_wind := Vector3.ZERO

static var _quality := -1
static var _wind_kit: Script = null
static var _wind_kit_checked := false


## Registers the project settings so that they show up in Project Settings. Safe to call often.
static func register_project_settings() -> void:
	_add_setting(SETTING_QUALITY, Quality.HIGH, PROPERTY_HINT_ENUM, "Low,Medium,High,Ultra")
	_add_setting(SETTING_MAX_ACTIVE, 16, PROPERTY_HINT_RANGE, "1,256,1,or_greater")
	_add_setting(SETTING_SLEEP_DISTANCE, 60.0, PROPERTY_HINT_RANGE, "5,1000,1,or_greater,suffix:m")
	_add_setting(SETTING_WIND_SCALE, 1.0, PROPERTY_HINT_RANGE, "0,10,0.05,or_greater")


static func _add_setting(key: String, default: Variant, hint: PropertyHint, hint_string: String) -> void:
	if not ProjectSettings.has_setting(key):
		ProjectSettings.set_setting(key, default)
	ProjectSettings.set_initial_value(key, default)
	ProjectSettings.add_property_info({"name": key, "type": typeof(default), "hint": hint, "hint_string": hint_string})


## The quality that cloth uses when its own quality is set to "Inherit".
static func get_quality() -> Quality:
	if _quality < 0:
		_quality = clampi(int(ProjectSettings.get_setting(SETTING_QUALITY, Quality.HIGH)), 0, 3)
	return _quality as Quality


## Changes the quality for all cloth that follows the project quality. The cloth is rebuilt, so it
## starts again from its rest shape.
static func set_quality(quality: Quality) -> void:
	if get_quality() == quality:
		return
	_quality = quality
	var tree := Engine.get_main_loop() as SceneTree
	if tree != null:
		tree.call_group(&"noa_cloth", &"_on_quality_changed")


## How many cloths the game simulates at the same time. The nearest ones win, the rest sleep.
static func get_max_active() -> int:
	return maxi(1, int(ProjectSettings.get_setting(SETTING_MAX_ACTIVE, 16)))


static func set_max_active(count: int) -> void:
	ProjectSettings.set_setting(SETTING_MAX_ACTIVE, maxi(1, count))


## Cloth further away than this from the camera (times the cloth's own factor) sleeps.
static func get_sleep_distance() -> float:
	return float(ProjectSettings.get_setting(SETTING_SLEEP_DISTANCE, 60.0))


static func get_wind_scale() -> float:
	return float(ProjectSettings.get_setting(SETTING_WIND_SCALE, 1.0))


static func spacing_for(quality: Quality) -> float:
	return SPACING[quality]


static func precision_for(quality: Quality) -> int:
	return PRECISION[quality]


static func max_points_for(quality: Quality) -> int:
	return MAX_POINTS[quality]


## True when the Wind Kit package is installed and a WindSystem has published a wind.
static func has_wind_kit() -> bool:
	if not _wind_kit_checked:
		_wind_kit_checked = true
		if ResourceLoader.exists(WIND_KIT_SCRIPT):
			_wind_kit = load(WIND_KIT_SCRIPT)
	return _wind_kit != null and float(_wind_kit.get("time")) > 0.0


## The wind at a world position as a vector in metres per second: the Wind Kit's wind (with its gust
## bands) plus [member manual_wind].
static func wind_at(world_position: Vector3) -> Vector3:
	var wind := manual_wind
	if has_wind_kit():
		var flow: Vector2 = _wind_kit.call("flow_at", Vector2(world_position.x, world_position.z))
		wind += Vector3(flow.x, 0.0, flow.y)
	return wind
