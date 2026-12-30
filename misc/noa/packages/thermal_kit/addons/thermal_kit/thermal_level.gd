class_name ThermalLevel
extends RefCounted
## The heat scale the kit uses everywhere, from 0 (cool) to 4 (about to be shut down).
## It follows the levels of Android's thermal status, which is the only widely available
## device-wide signal, so other sources are mapped onto it.

const NORMAL := 0
const LIGHT := 1
const MODERATE := 2
const SEVERE := 3
const CRITICAL := 4

const NAMES: PackedStringArray = ["Normal", "Light", "Moderate", "Severe", "Critical"]


static func name_of(level: int) -> String:
	return NAMES[clampi(level, 0, NAMES.size() - 1)]


## Maps the value of android.os.PowerManager.getCurrentThermalStatus() (0 none, 1 light, 2 moderate,
## 3 severe, 4 critical, 5 emergency, 6 shutdown) to the kit's scale. Emergency and shutdown count as critical.
static func from_android_status(status: int) -> int:
	return clampi(status, 0, CRITICAL)


## Maps a temperature in degrees Celsius to a level with four ascending thresholds
## (light, moderate, severe, critical). Missing or wrong thresholds count as "never".
static func from_temperature(temperature_c: float, thresholds: PackedFloat32Array) -> int:
	if is_nan(temperature_c):
		return NORMAL
	var level := NORMAL
	for i in mini(thresholds.size(), CRITICAL):
		if temperature_c >= thresholds[i]:
			level = i + 1
	return level
