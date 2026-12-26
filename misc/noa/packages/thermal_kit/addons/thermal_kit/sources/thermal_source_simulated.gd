class_name ThermalSourceSimulated
extends ThermalSource
## A heat state the developer sets by hand, for testing without a hot phone. While it is active it replaces
## the readings of every other source. It can hold a level, or heat up and cool down along a ramp.
##
## Control it from code ([method set_level], [method ramp_to]), with the debug overlay, with the project setting
## [code]thermal_kit/simulate_level[/code], the environment variable [code]GODOT_THERMAL_SIM[/code] or the command
## line argument [code]-- --thermal-sim=3[/code]. The governor only listens to the last three in debug builds,
## so that players cannot switch the game's reactions on from outside.

## -1 means "not simulating". 0 to 4 forces that level.
@export_range(-1, 4) var level: int = -1
## Temperature reported while simulating, NAN for none.
@export var temperature_c: float = NAN
## Headroom reported while simulating, NAN for none.
@export var headroom: float = NAN

var _ramp_from: float = 0.0
var _ramp_to: float = 0.0
var _ramp_time: float = 0.0
var _ramp_elapsed: float = 0.0
var _ramping: bool = false


func get_id() -> String:
	return "simulated"


func is_real_sensor() -> bool:
	return false


func is_active() -> bool:
	return level >= 0 or _ramping


## Holds [param p_level] (0 to 4) until [method stop] is called.
func set_level(p_level: int, p_temperature_c: float = NAN, p_headroom: float = NAN) -> void:
	_ramping = false
	level = clampi(p_level, 0, ThermalLevel.CRITICAL)
	temperature_c = p_temperature_c
	headroom = p_headroom


## Moves the simulated level smoothly (as a fraction of a level, rounded down when read) from the current one to
## [param p_level] in [param seconds]. Starts from 0 when nothing was simulated.
func ramp_to(p_level: int, seconds: float) -> void:
	_ramp_from = float(level) if level >= 0 else 0.0
	if _ramping:
		_ramp_from = _current_ramp_value()
	_ramp_to = float(clampi(p_level, 0, ThermalLevel.CRITICAL))
	_ramp_time = maxf(seconds, 0.001)
	_ramp_elapsed = 0.0
	_ramping = true
	level = int(_ramp_from)


func stop() -> void:
	_ramping = false
	level = -1
	temperature_c = NAN
	headroom = NAN


func frame(delta: float) -> void:
	if not _ramping:
		return
	_ramp_elapsed += delta
	level = int(_current_ramp_value())
	if _ramp_elapsed >= _ramp_time:
		_ramping = false
		level = int(_ramp_to)


func _current_ramp_value() -> float:
	return lerpf(_ramp_from, _ramp_to + 0.999 if _ramp_to > _ramp_from else _ramp_to, clampf(_ramp_elapsed / _ramp_time, 0.0, 1.0))


func poll() -> ThermalReading:
	if not is_active():
		return ThermalReading.unavailable(get_id(), "not simulating")
	var r := ThermalReading.new()
	r.source = get_id()
	r.real = false
	r.overrides = true
	r.level = clampi(level, 0, ThermalLevel.CRITICAL)
	r.temperature_c = temperature_c
	r.headroom = headroom
	r.note = "simulated"
	return r
