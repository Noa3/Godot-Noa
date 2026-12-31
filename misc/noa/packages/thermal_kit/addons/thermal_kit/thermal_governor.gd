class_name ThermalGovernor
extends Node
## Watches the heat state of the device and runs the developer's rules. Put one in the scene (or make it an autoload),
## give it a [ThermalProfile] and connect to its signals. Without a profile it only watches.
##
## [codeblock]
## func _ready():
##     $ThermalGovernor.level_changed.connect(func(level, _before): print("heat: ", ThermalLevel.name_of(level)))
## [/codeblock]
##
## What it does, once per poll interval (one second by default):
## [br]1. asks every source for a reading and merges them: a simulation wins, then real sensors, then the frame-time guess;
## [br]2. turns the merged reading into a steady [member level] (rises at once, falls after [member ThermalProfile.level_fall_delay]);
## [br]3. starts and ends the profile's rules after their delays;
## [br]4. keeps the reactions of the active rules in effect, and puts everything back when the rules end or the governor leaves the tree.
##
## It never guesses: [method get_report] lists which source works, which does not and why, and which reaction found no target.

## The heat level changed (after the fall delay). Both values are [ThermalLevel] numbers.
signal level_changed(level: int, previous: int)
## A new merged reading arrived (once per poll interval).
signal reading_updated(reading: ThermalReading)
## A rule started. Connect here to react with your own code (show a hint, lower the music, save the game).
signal rule_activated(rule: ThermalRule)
## A rule ended.
signal rule_deactivated(rule: ThermalRule)

## What to watch for and how to react. Empty: only watching.
@export var profile: ThermalProfile
## Works at all. Turn off to freeze everything (the active reactions are given back).
@export var active: bool = true
## Adds the debug overlay (a graph and buttons for the simulated heat) in debug builds. F10 shows and hides it.
@export var show_debug_overlay: bool = false
## Prints every level change and every rule start and end to the console.
@export var log_changes: bool = true

## The steady heat level, see [ThermalLevel].
var level: int = ThermalLevel.NORMAL
## The newest merged reading, or null before the first poll.
var reading: ThermalReading = null
## The rules that are active now.
var active_rules: Array[ThermalRule] = []
## The last readings of the level (0 to 4) and of the temperature (NAN when unknown), one per poll, oldest first, for graphs.
var history_levels: PackedFloat32Array = PackedFloat32Array()
var history_temperatures: PackedFloat32Array = PackedFloat32Array()
const HISTORY_SIZE := 180

var _sources: Array[ThermalSource] = []
var _sim: ThermalSourceSimulated = ThermalSourceSimulated.new()
var _readings: Array[ThermalReading] = []
var _since_poll: float = 0.0
var _started: bool = false
var _raw_level: int = ThermalLevel.NORMAL
var _rise_timer: float = 0.0
var _fall_timer: float = 0.0
var _rule_state: Dictionary = {}  # ThermalRule -> {"active": bool, "timer": float}
var _applied: Dictionary = {}  # key -> {"reaction", "baseline", "set"}
var _events_applied: Array[ThermalReaction] = []
var _problems: Dictionary = {}  # key or description -> text
var _last_usec: int = 0
var _dirty: bool = true
var _overlay: Node = null


## The project settings of the kit, with their defaults. The plugin calls this when it is enabled.
static func declare_project_settings() -> void:
	if not ProjectSettings.has_setting("thermal_kit/simulate_level"):
		ProjectSettings.set_setting("thermal_kit/simulate_level", -1)
	ProjectSettings.set_initial_value("thermal_kit/simulate_level", -1)
	ProjectSettings.add_property_info({
		"name": "thermal_kit/simulate_level",
		"type": TYPE_INT,
		"hint": PROPERTY_HINT_RANGE,
		"hint_string": "-1,4,1",
	})


## True when two values are the same for our purposes: numbers are compared with a tolerance, because the engine stores
## many properties as 32-bit floats and gives back a slightly different number than was written.
static func values_match(a: Variant, b: Variant) -> bool:
	if (a is float or a is int) and (b is float or b is int):
		return absf(float(a) - float(b)) <= 0.0001 * maxf(1.0, absf(float(b)))
	return typeof(a) == typeof(b) and a == b


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	_start()
	if show_debug_overlay and (OS.is_debug_build() or (profile != null and profile.allow_simulation_in_release)):
		_overlay = ThermalDebugOverlay.new()
		add_child(_overlay)


func _exit_tree() -> void:
	release_all()
	_started = false


func _start() -> void:
	if _started:
		return
	_started = true
	_sources.clear()
	var list: Array[ThermalSource] = profile.sources if profile != null and not profile.sources.is_empty() else ThermalProfile.default_sources()
	for s in list:
		if s != null and s.enabled:
			_sources.append(s)
	_sim.stop()
	for s in _sources:
		s.start(self)
	_sim.start(self)
	_apply_external_simulation()
	_last_usec = Time.get_ticks_usec()
	_dirty = true


## Starts the governor again after [method set_profile] or a change of sources.
func restart() -> void:
	release_all()
	_started = false
	level = ThermalLevel.NORMAL
	_raw_level = ThermalLevel.NORMAL
	_rule_state.clear()
	active_rules.clear()
	reading = null
	_start()


func set_profile(p_profile: ThermalProfile) -> void:
	profile = p_profile
	if is_inside_tree():
		restart()


func _apply_external_simulation() -> void:
	if not (OS.is_debug_build() or (profile != null and profile.allow_simulation_in_release)):
		return
	var wanted := -1
	if ProjectSettings.has_setting("thermal_kit/simulate_level"):
		wanted = int(ProjectSettings.get_setting("thermal_kit/simulate_level"))
	var env := OS.get_environment("GODOT_THERMAL_SIM")
	if env.is_valid_int():
		wanted = env.to_int()
	for arg in OS.get_cmdline_user_args() + OS.get_cmdline_args():
		if arg.begins_with("--thermal-sim="):
			var v := arg.get_slice("=", 1)
			if v.is_valid_int():
				wanted = v.to_int()
	if wanted >= 0:
		_sim.set_level(wanted)


# ---------- simulation ----------

## Pretends the device has this heat level, until [method stop_simulation]. Works in every build when called from code;
## only the outside switches (command line and so on) are limited to debug builds.
func simulate(p_level: int, p_temperature_c: float = NAN, p_headroom: float = NAN) -> void:
	_sim.set_level(p_level, p_temperature_c, p_headroom)


## Heats the simulated device up (or cools it down) to [param p_level] over [param seconds].
func simulate_ramp(p_level: int, seconds: float) -> void:
	_sim.ramp_to(p_level, seconds)


func stop_simulation() -> void:
	_sim.stop()


func is_simulating() -> bool:
	return _sim.is_active()


# ---------- stepping ----------

func _process(_delta: float) -> void:
	var now := Time.get_ticks_usec()
	var dt := float(now - _last_usec) / 1000000.0
	_last_usec = now
	step(minf(dt, 1.0))


## Advances the governor by [param delta] seconds of real time. Called every frame by the node; call it yourself with a
## fixed time in tests.
func step(delta: float) -> void:
	if not active:
		if not _applied.is_empty() or not _events_applied.is_empty():
			release_all()
		return
	if not _started:
		_start()
	for s in _sources:
		s.frame(delta)
	_sim.frame(delta)
	var interval := profile.poll_interval if profile != null else 1.0
	_since_poll += delta
	if _since_poll >= interval or reading == null:
		_since_poll = 0.0
		poll_now()
	_update_level(delta)
	_update_rules(delta)
	if _dirty:
		_dirty = false
		_reconcile()


## Asks all sources right now and merges the answers.
func poll_now() -> void:
	_readings.clear()
	var sim_reading := _sim.poll()
	if sim_reading.available:
		_readings.append(sim_reading)
	for s in _sources:
		_readings.append(s.poll())
	reading = _merge(_readings)
	_raw_level = reading.level
	history_levels.append(float(level))
	history_temperatures.append(reading.temperature_c)
	if history_levels.size() > HISTORY_SIZE:
		history_levels = history_levels.slice(history_levels.size() - HISTORY_SIZE)
		history_temperatures = history_temperatures.slice(history_temperatures.size() - HISTORY_SIZE)
	_dirty = true  # keeps the reactions in step with changes the game made meanwhile
	reading_updated.emit(reading)


func _merge(list: Array[ThermalReading]) -> ThermalReading:
	for r in list:
		if r.available and r.overrides:
			return r
	var merged := ThermalReading.new()
	merged.source = "none"
	merged.real = false
	merged.available = false
	merged.note = "no source reports a heat state on this device"
	var always_guess := profile != null and profile.frame_time_always
	var has_real := false
	for r in list:
		if r.available and r.real:
			has_real = true
	for r in list:
		if not r.available:
			continue
		if not r.real and has_real and not always_guess:
			continue
		var better := not merged.available or r.level > merged.level
		if better:
			merged.level = r.level
			merged.source = r.source
			merged.real = r.real
			merged.note = r.note
			merged.extra = r.extra
		merged.available = true
		if not is_nan(r.temperature_c) and (is_nan(merged.temperature_c) or r.temperature_c > merged.temperature_c):
			merged.temperature_c = r.temperature_c
		if not is_nan(r.headroom) and (is_nan(merged.headroom) or r.headroom > merged.headroom):
			merged.headroom = r.headroom
	return merged


func _update_level(delta: float) -> void:
	var rise := profile.level_rise_delay if profile != null else 0.0
	var fall := profile.level_fall_delay if profile != null else 15.0
	if _raw_level > level:
		_fall_timer = 0.0
		_rise_timer += delta
		if _rise_timer >= rise:
			_set_level(_raw_level)
	elif _raw_level < level:
		_rise_timer = 0.0
		_fall_timer += delta
		if _fall_timer >= fall:
			_set_level(_raw_level)
	else:
		_rise_timer = 0.0
		_fall_timer = 0.0


func _set_level(new_level: int) -> void:
	var previous := level
	level = new_level
	_rise_timer = 0.0
	_fall_timer = 0.0
	if log_changes:
		print("Thermal Kit: heat level %s -> %s (%s)" % [ThermalLevel.name_of(previous), ThermalLevel.name_of(level), reading.source if reading != null else "?"])
	level_changed.emit(level, previous)


func _update_rules(delta: float) -> void:
	if profile == null or reading == null:
		return
	var temperature := reading.temperature_c
	var headroom := reading.headroom
	for rule in profile.rules:
		if rule == null:
			continue
		var state: Dictionary = _rule_state.get(rule, {"active": false, "timer": 0.0})
		var met := rule.is_met(level, temperature, headroom, state["active"])
		if met == state["active"]:
			state["timer"] = 0.0
		else:
			state["timer"] += delta
			var needed := rule.enter_delay if met else rule.exit_delay
			if state["timer"] >= needed:
				state["active"] = met
				state["timer"] = 0.0
				_dirty = true
				if met:
					active_rules.append(rule)
					if log_changes:
						print("Thermal Kit: rule '%s' started" % rule.get_display_name())
					rule_activated.emit(rule)
				else:
					active_rules.erase(rule)
					if log_changes:
						print("Thermal Kit: rule '%s' ended" % rule.get_display_name())
					rule_deactivated.emit(rule)
		_rule_state[rule] = state


# ---------- reactions ----------

func _ordered_active_rules() -> Array[ThermalRule]:
	var ordered: Array[ThermalRule] = active_rules.duplicate()
	# Stable: rules with the same level stay in the order of the profile, a later one wins on a shared key.
	var index: Dictionary = {}
	if profile != null:
		for i in profile.rules.size():
			index[profile.rules[i]] = i
	ordered.sort_custom(func(a: ThermalRule, b: ThermalRule) -> bool:
		if a.min_level != b.min_level:
			return a.min_level < b.min_level
		return index.get(a, 0) < index.get(b, 0))
	return ordered


func _reconcile() -> void:
	var desired: Dictionary = {}
	var events: Array[ThermalReaction] = []
	for rule in _ordered_active_rules():
		for r in rule.reactions:
			if r == null:
				continue
			var key := r.get_key()
			if key == "":
				if not events.has(r):
					events.append(r)
			else:
				desired[key] = r
	_problems.clear()
	# Give back the values nobody wants anymore, newest first.
	var keys := _applied.keys()
	keys.reverse()
	for key in keys:
		if not desired.has(key):
			_release_key(key)
	for key in desired:
		_apply_key(key, desired[key])
	# Event reactions: end the ones that are gone, start the new ones, tick the rest.
	for i in range(_events_applied.size() - 1, -1, -1):
		var old := _events_applied[i]
		if not events.has(old):
			old.restore(self)
			_events_applied.remove_at(i)
	for r in events:
		if not _events_applied.has(r):
			_events_applied.append(r)
			r.apply(self)
		else:
			r.tick(self)
		var p := r.problem(self)
		if p != "":
			_problems["%s" % r.describe()] = p


func _apply_key(key: String, r: ThermalReaction) -> void:
	var current: Variant = r.read_key(self, key)
	if current == null:
		_problems[key] = r.problem(self) if r.problem(self) != "" else "target not found"
		if _applied.has(key):
			_applied.erase(key)
		return
	var state: Dictionary = _applied.get(key, {})
	if state.is_empty():
		state = {"reaction": r, "baseline": current, "set": null}
	elif state["set"] != null and not values_match(current, state["set"]):
		state["baseline"] = current  # the game changed it: its value is the new normal
	state["reaction"] = r
	var wanted: Variant = r.target_value(state["baseline"])
	if wanted != null and not values_match(current, wanted):
		r.write_key(self, key, wanted)
	state["set"] = wanted
	_applied[key] = state
	var p := r.problem(self)
	if p != "":
		_problems[key] = p


func _release_key(key: String) -> void:
	var state: Dictionary = _applied[key]
	var r: ThermalReaction = state["reaction"]
	var current: Variant = r.read_key(self, key)
	if current != null and state["set"] != null and values_match(current, state["set"]):
		r.write_key(self, key, state["baseline"])
	_applied.erase(key)


## Gives every changed value back and ends every event reaction, and clears the rule state. Called when the node leaves
## the tree and when [member active] turns off.
func release_all() -> void:
	var keys := _applied.keys()
	keys.reverse()
	for key in keys:
		_release_key(key)
	for i in range(_events_applied.size() - 1, -1, -1):
		_events_applied[i].restore(self)
	_events_applied.clear()
	for rule in active_rules.duplicate():
		_rule_state[rule] = {"active": false, "timer": 0.0}
	active_rules.clear()
	_dirty = true


# ---------- report ----------

## Everything a developer needs to know why something does or does not happen.
func get_report() -> Dictionary:
	var source_lines: Array[Dictionary] = []
	for r in _readings:
		source_lines.append({"id": r.source, "available": r.available, "real": r.real, "level": r.level, "temperature_c": r.temperature_c, "note": r.note})
	var rules_lines: Array[Dictionary] = []
	if profile != null:
		for rule in profile.rules:
			if rule == null:
				continue
			rules_lines.append({"name": rule.get_display_name(), "active": active_rules.has(rule), "has_condition": rule.has_condition(), "reactions": rule.reactions.size()})
	var applied_lines: Array[String] = []
	for key in _applied:
		var st: Dictionary = _applied[key]
		if st["set"] == null or values_match(st["set"], st["baseline"]):
			continue  # nothing is actually changed (a cap above the game's own value, Custom quality)
		applied_lines.append("%s: %s (normal %s)" % [key, st["set"], st["baseline"]])
	return {
		"level": level,
		"level_name": ThermalLevel.name_of(level),
		"raw_level": _raw_level,
		"reading": reading.to_dict() if reading != null else {},
		"has_heat_information": reading != null and reading.available,
		"real_sensor": reading != null and reading.available and reading.real and not reading.overrides,
		"simulating": _sim.is_active(),
		"sources": source_lines,
		"rules": rules_lines,
		"applied": applied_lines,
		"problems": _problems.duplicate(),
		"platform": OS.get_name(),
	}


func format_report() -> String:
	var rep := get_report()
	var lines: PackedStringArray = []
	lines.append("Thermal Kit on %s: level %s%s" % [rep["platform"], rep["level_name"], " (simulated)" if rep["simulating"] else ""])
	if not rep["has_heat_information"]:
		lines.append("  No source reports a heat state on this device. Rules cannot start.")
	elif not rep["real_sensor"] and not rep["simulating"]:
		lines.append("  No real heat sensor here: the level is a guess from frame times.")
	for s in rep["sources"]:
		lines.append("  source %s: %s%s" % [s["id"], ("level %s" % ThermalLevel.name_of(s["level"])) if s["available"] else "unavailable", (" - " + s["note"]) if s["note"] != "" else ""])
	for r in rep["rules"]:
		lines.append("  rule '%s': %s%s" % [r["name"], "ACTIVE" if r["active"] else "idle", "" if r["has_condition"] else " (no limit set, never starts)"])
	for a in rep["applied"]:
		lines.append("  in effect: " + a)
	for k in rep["problems"]:
		lines.append("  problem: %s: %s" % [k, rep["problems"][k]])
	return "\n".join(lines)
