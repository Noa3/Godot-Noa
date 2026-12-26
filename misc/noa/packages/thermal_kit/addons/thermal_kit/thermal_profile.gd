class_name ThermalProfile
extends Resource
## The developer's decisions in one resource: where heat readings come from, how steady the level is, and which
## rules react. Save it as a [code].tres[/code] file next to the game and give it to the [ThermalGovernor].
## A governor without a profile only watches and reports; it never changes anything.

## Where the readings come from. Empty means the defaults: Android, Linux sensors and, as a fallback, frame-time pressure.
@export var sources: Array[ThermalSource] = []
## The reactions, checked in the order of their level.
@export var rules: Array[ThermalRule] = []
## Seconds between two readings. Android allows a thermal forecast about once a second; there is no gain below that.
@export_range(0.25, 30.0, 0.25, "suffix:s") var poll_interval: float = 1.0
## How long the reading has to stay higher before the reported level rises. 0 follows at once, which is right for Android
## (the system has already smoothed it).
@export_range(0.0, 60.0, 0.5, "suffix:s") var level_rise_delay: float = 0.0
## How long the reading has to stay lower before the reported level falls. Heat leaves slowly; this keeps the level from flickering.
@export_range(0.0, 300.0, 0.5, "suffix:s") var level_fall_delay: float = 15.0
## When on, frame-time pressure is used together with real sensors (the higher one wins). When off (default), it only
## stands in when no real sensor works, because a slow frame is not always a hot device.
@export var frame_time_always: bool = false
## The simulation switches (command line, environment variable, project setting) only work in debug builds, so that nobody
## can switch the game's reactions on from outside. Turn this on to allow them in exported games, for example for a test build.
@export var allow_simulation_in_release: bool = false


## The sources used when [member sources] is empty.
static func default_sources() -> Array[ThermalSource]:
	var list: Array[ThermalSource] = []
	list.append(ThermalSourceAndroid.new())
	list.append(ThermalSourceLinux.new())
	list.append(ThermalSourceLoad.new())
	return list


## A starting point to read, copy and change, not something that runs by itself: three rules from light to severe heat that lower the
## 3D resolution and the frame rate. Assign it to a governor only if these are the reactions you want.
static func make_example() -> ThermalProfile:
	var profile := ThermalProfile.new()
	var light := ThermalRule.new()
	light.rule_name = "Warm"
	light.min_level = ThermalLevel.LIGHT
	light.enter_delay = 20.0
	var res_light := ThermalReactionResolution.new()
	res_light.factor = 0.9
	light.reactions = [res_light]
	var moderate := ThermalRule.new()
	moderate.rule_name = "Hot"
	moderate.min_level = ThermalLevel.MODERATE
	var res_mod := ThermalReactionResolution.new()
	res_mod.factor = 0.8
	var fps_mod := ThermalReactionMaxFps.new()
	fps_mod.max_fps = 60
	moderate.reactions = [res_mod, fps_mod]
	var severe := ThermalRule.new()
	severe.rule_name = "Very hot"
	severe.min_level = ThermalLevel.SEVERE
	severe.enter_delay = 2.0
	var res_sev := ThermalReactionResolution.new()
	res_sev.factor = 0.65
	var fps_sev := ThermalReactionMaxFps.new()
	fps_sev.max_fps = 30
	var quality := ThermalReactionQualityCap.new()
	quality.max_level = 1
	severe.reactions = [res_sev, fps_sev, quality]
	profile.rules = [light, moderate, severe]
	return profile
