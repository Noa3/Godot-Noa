class_name ThermalRule
extends Resource
## One decision of the developer: "when the device is this hot (for this long), do these things". The rule is active
## while its condition has held for [member enter_delay] seconds, and ends when the condition has been gone for
## [member exit_delay] seconds. While active, its [member reactions] are in effect.
##
## The condition is met when ANY of the three limits is reached: the heat level, the temperature or Android's headroom
## forecast. A limit of 0 is off. A rule with all limits off never becomes active.

@export var rule_name: String = ""
## Active from this level on: 0 off, 1 light, 2 moderate, 3 severe, 4 critical (see [ThermalLevel]).
@export_range(0, 4) var min_level: int = 0
## Active from this temperature on (degrees Celsius), 0 off. Only sources that know a temperature (Linux) can trigger it.
@export var temperature_above_c: float = 0.0
## The rule only ends when the temperature fell this far below the limit, so that it does not flip back and forth.
@export var temperature_exit_margin_c: float = 3.0
## Active from this headroom on, 0 off. Android's forecast: 0.8 means "in ten seconds the device will be close to severe throttling".
@export var headroom_above: float = 0.0
## The rule only ends when the headroom fell this far below the limit.
@export var headroom_exit_margin: float = 0.1
## The condition has to hold this long before the rule starts. A minute keeps a short spike from changing the game.
@export var enter_delay: float = 5.0
## The condition has to be gone this long before the rule ends. Gives the device time to really cool down.
@export var exit_delay: float = 30.0
## What happens while the rule is active.
@export var reactions: Array[ThermalReaction] = []


func get_display_name() -> String:
	if rule_name != "":
		return rule_name
	if min_level > 0:
		return "from %s" % ThermalLevel.name_of(min_level)
	return "rule"


## Whether the rule has any limit at all.
func has_condition() -> bool:
	return min_level > 0 or temperature_above_c > 0.0 or headroom_above > 0.0


## Whether the limits are reached for this heat state. [param was_active] makes the exit margins apply.
func is_met(level: int, temperature_c: float, headroom: float, was_active: bool) -> bool:
	if min_level > 0 and level >= min_level:
		return true
	if temperature_above_c > 0.0 and not is_nan(temperature_c):
		var limit := temperature_above_c - (temperature_exit_margin_c if was_active else 0.0)
		if temperature_c >= limit:
			return true
	if headroom_above > 0.0 and not is_nan(headroom):
		var hlimit := headroom_above - (headroom_exit_margin if was_active else 0.0)
		if headroom >= hlimit:
			return true
	return false
