@tool
class_name WindSystem
extends Node
## The wind of the scene. Put one of these in the scene (or add it as an autoload): it evolves the
## wind over time and publishes it as global shader parameters, so grass, trees, particles and
## water that use wind_global.gdshaderinc all sway in the same wind with travelling gust bands.
##
## Your game only decides two things: [member storminess] (0 = calm, 0.18 = fair-weather breeze,
## 0.5 = rain front, 0.9 = storm) and [member bearing_from]. Change them from your weather code;
## the wind eases to the new values over [member ease_seconds].
##
## Direction convention: -z is north, +x is east.

## Emitted every frame after the wind was published.
signal wind_changed(state: WindState)

## Weather in one number: 0 = calm, 0.18 = fair-weather breeze, 0.5 = rain front, 0.9 = storm.
@export_range(0.0, 1.0, 0.01) var storminess := 0.18
## Compass bearing the wind comes FROM, in degrees (0 = from the north, 270 = from the west).
@export_range(-360.0, 360.0, 0.5, "degrees") var bearing_from := 270.0
## Tuning of the wind feel. Leave empty for the defaults.
@export var settings: WindSettings
## Seconds a change of storminess or bearing takes to arrive (0 = at once).
@export_range(0.0, 120.0, 0.5, "suffix:s") var ease_seconds := 20.0
## Speed of the wind clock (0 freezes the wind, 1 = real time).
@export_range(0.0, 20.0, 0.1) var time_scale := 1.0
## Animate the wind in the editor viewport too.
@export var run_in_editor := true
## Values copied into other nodes or resources that have their own wind setting.
@export var bindings: Array[WindBinding] = []

## The wind clock in seconds. Save and restore it with your savegame to continue the same wind.
var wind_time := 0.0
## The wind of the last frame.
var state: WindState

var _storm_now := 0.18
var _bearing_now := 270.0


func _init() -> void:
	settings = WindSettings.new()


func _enter_tree() -> void:
	WindGlobals.declare()


func _ready() -> void:
	# Start at the set values, not eased in from the defaults.
	_storm_now = storminess
	_bearing_now = bearing_from
	_update(0.0)


func _process(delta: float) -> void:
	if Engine.is_editor_hint() and not run_in_editor:
		return
	_update(delta)


## Puts the wind at the set values at once, skipping the easing (a scene change, a loaded game).
func snap() -> void:
	_storm_now = storminess
	_bearing_now = bearing_from
	_update(0.0)


func _update(delta: float) -> void:
	if delta > 0.0:
		wind_time += delta * time_scale
		if ease_seconds <= 0.0:
			_storm_now = storminess
			_bearing_now = bearing_from
		else:
			# About 95 percent of the way after ease_seconds.
			var k := 1.0 - exp(-delta * 3.0 / ease_seconds)
			_storm_now = lerpf(_storm_now, storminess, k)
			_bearing_now = rad_to_deg(lerp_angle(deg_to_rad(_bearing_now), deg_to_rad(bearing_from), k))
	var s := settings if settings != null else WindSettings.new()
	state = WindModel.evaluate(s, _storm_now, WindModel.heading_from_bearing(_bearing_now), wind_time)
	WindGlobals.publish(state, wind_time)
	for b in bindings:
		if b != null:
			b.apply(self, state)
	wind_changed.emit(state)
