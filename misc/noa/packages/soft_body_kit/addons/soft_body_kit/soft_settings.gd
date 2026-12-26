class_name SoftSettings
extends RefCounted
## The settings that all soft regions and objects of the Soft Body Kit share: quality level, how
## many regions simulate at once and how far away they are simulated.
##
## The developer sets the defaults in the project settings (Noa > Soft Body), the player can change
## the quality while the game runs: [code]SoftSettings.set_quality(SoftSettings.Quality.LOW)[/code].
## Rigs that follow the project quality are rebuilt at once.

## Quality level of the precise regions. It decides how fine the lattice is and how many solver
## steps a frame has.
enum Quality { LOW, MEDIUM, HIGH, ULTRA }

const SETTING_QUALITY := "noa/soft_body/quality"
const SETTING_MAX_ACTIVE := "noa/soft_body/max_active_regions"
const SETTING_SLEEP_DISTANCE := "noa/soft_body/sleep_distance"
const SETTING_THREADS := "noa/soft_body/use_worker_threads"

## Cell size of the lattice in metres for a 1.75 m character, per quality level.
const CELL_SIZE := [0.060, 0.045, 0.035, 0.025]
## Small solver steps per frame, per quality level.
const SUBSTEPS := [2, 3, 4, 6]
## Upper limit of particles in one region, per quality level.
const MAX_PARTICLES := [80, 160, 300, 600]

static var _quality := -1


## Registers the project settings so that they show up in Project Settings. Safe to call often.
static func register_project_settings() -> void:
	_add_setting(SETTING_QUALITY, Quality.HIGH, PROPERTY_HINT_ENUM, "Low,Medium,High,Ultra")
	_add_setting(SETTING_MAX_ACTIVE, 8, PROPERTY_HINT_RANGE, "1,128,1,or_greater")
	_add_setting(SETTING_SLEEP_DISTANCE, 25.0, PROPERTY_HINT_RANGE, "2,500,0.5,or_greater,suffix:m")
	_add_setting(SETTING_THREADS, true, PROPERTY_HINT_NONE, "")


static func _add_setting(key: String, default: Variant, hint: PropertyHint, hint_string: String) -> void:
	if not ProjectSettings.has_setting(key):
		ProjectSettings.set_setting(key, default)
	ProjectSettings.set_initial_value(key, default)
	ProjectSettings.add_property_info({"name": key, "type": typeof(default), "hint": hint, "hint_string": hint_string})


## The quality that rigs use when their own quality is set to "Inherit".
static func get_quality() -> Quality:
	if _quality < 0:
		_quality = clampi(int(ProjectSettings.get_setting(SETTING_QUALITY, Quality.HIGH)), 0, 3)
	return _quality as Quality


## Changes the quality for all rigs that follow the project quality. They are rebuilt, so the soft
## parts start again from their rest shape.
static func set_quality(quality: Quality) -> void:
	if get_quality() == quality:
		return
	_quality = quality
	var tree := Engine.get_main_loop() as SceneTree
	if tree != null:
		tree.call_group(&"noa_soft_rigs", &"_on_quality_changed")


## How many regions the game simulates at the same time. The nearest ones win, the rest sleep (they
## keep their last pose, or fall back to the skeleton's pose when they are far away).
static func get_max_active() -> int:
	return maxi(1, int(ProjectSettings.get_setting(SETTING_MAX_ACTIVE, 8)))


static func set_max_active(count: int) -> void:
	ProjectSettings.set_setting(SETTING_MAX_ACTIVE, maxi(1, count))


## Rigs further away than this from the camera do not simulate; the body shows the plain skinned pose.
static func get_sleep_distance() -> float:
	return float(ProjectSettings.get_setting(SETTING_SLEEP_DISTANCE, 25.0))


static func use_worker_threads() -> bool:
	return bool(ProjectSettings.get_setting(SETTING_THREADS, true))


static func cell_size_for(quality: Quality) -> float:
	return CELL_SIZE[quality]


static func substeps_for(quality: Quality) -> int:
	return SUBSTEPS[quality]


static func max_particles_for(quality: Quality) -> int:
	return MAX_PARTICLES[quality]
