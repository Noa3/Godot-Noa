class_name DestructionSettings
extends RefCounted
## The settings that all breakable things of the Destruction Kit share: how many loose pieces may
## exist at once, how long they stay, and how many pieces are dropped as dust.
##
## The developer sets the defaults in the project settings (Noa > Destruction); the player can change
## the quality while the game runs: [code]DestructionSettings.set_quality(DestructionSettings.Quality.LOW)[/code].
## It applies to everything that breaks from then on.

enum Quality { LOW, MEDIUM, HIGH, ULTRA }

const SETTING_QUALITY := "noa/destruction/quality"
const SETTING_MAX_PIECES := "noa/destruction/max_loose_pieces"
const SETTING_LIFETIME := "noa/destruction/debris_lifetime"

## Loose pieces that may exist at once (all breakable things together), per quality level.
const MAX_PIECES := [60, 160, 400, 1000]
## Seconds a loose piece stays before it fades away, per quality level.
const LIFETIME := [4.0, 8.0, 15.0, 30.0]
## The share of small pieces that is kept as a real piece; the others vanish as dust (the game can
## show particles at [signal Destructible3D.piece_dust]).
const KEEP_SMALL := [0.0, 0.3, 0.7, 1.0]
## New loose bodies that one breakable thing creates per physics frame; the rest follow next frames.
const SPAWN_PER_FRAME := [6, 10, 16, 24]
## Collision layer of loose pieces (layer 18). Small pieces collide with the world but not with each other.
const DEBRIS_LAYER := 1 << 17

## Quality chosen at run time; -1 = read the project setting.
static var _quality := -1


static func register_project_settings() -> void:
	_add_setting(SETTING_QUALITY, Quality.HIGH, PROPERTY_HINT_ENUM, "Low,Medium,High,Ultra")
	_add_setting(SETTING_MAX_PIECES, 0, PROPERTY_HINT_RANGE, "0,5000,1,or_greater")
	_add_setting(SETTING_LIFETIME, 0.0, PROPERTY_HINT_RANGE, "0,600,0.5,or_greater,suffix:s")


static func _add_setting(key: String, default: Variant, hint: PropertyHint, hint_string: String) -> void:
	if not ProjectSettings.has_setting(key):
		ProjectSettings.set_setting(key, default)
	ProjectSettings.set_initial_value(key, default)
	ProjectSettings.add_property_info({"name": key, "type": typeof(default), "hint": hint, "hint_string": hint_string})


static func get_quality() -> Quality:
	if _quality < 0:
		_quality = clampi(int(ProjectSettings.get_setting(SETTING_QUALITY, Quality.HIGH)), 0, 3)
	return _quality as Quality


static func set_quality(quality: Quality) -> void:
	_quality = quality
	if DestructionManager.instance != null:
		DestructionManager.instance.enforce_limits()


## The limit on loose pieces: the project setting when it is above 0, else the quality level's.
static func get_max_pieces() -> int:
	var override := int(ProjectSettings.get_setting(SETTING_MAX_PIECES, 0))
	return override if override > 0 else MAX_PIECES[get_quality()]


static func get_lifetime() -> float:
	var override := float(ProjectSettings.get_setting(SETTING_LIFETIME, 0.0))
	return override if override > 0.0 else LIFETIME[get_quality()]


static func get_keep_small() -> float:
	return KEEP_SMALL[get_quality()]


static func get_spawn_per_frame() -> int:
	return SPAWN_PER_FRAME[get_quality()]
