@tool
@icon("res://addons/puppeteer/icons/puppeteer_figure.svg")
class_name PuppeteerFigure
extends Node2D
## A figure of the Puppeteer system, in the scene. Give it a [member data] (drag an imported ".puppet" file in) and
## the Inspector shows every slider of the figure, grouped, with its real range and default:
##
##   figure.set_parameter("head_angle_x", 20.0)            # in a script
##   figure.set("parameters/mouth_open", 0.5)              # the same, as a property
##   figure.expression = "smile"; figure.play_motion("nod")
##
## The properties "parameters/<id>" and "parts/<id>" can be keyed by an AnimationPlayer like any other property.
## The picture is made by a [PuppeteerBackend]: Puppeteer's own [PuppeteerRuntime], or the backend of another system.

signal hit_area_pressed(area: String, position: Vector2)
signal motion_finished(motion: String)

@export var data: PuppeteerFigureData:
	set(v):
		if data == v:
			return
		data = v
		_rebuild()
		notify_property_list_changed()

@export_group("Playback")
## false = nothing moves by itself (parameters stay as they are set).
@export var playing := true
@export_range(0.0, 8.0, 0.01, "or_greater") var speed_scale := 1.0
## Plays this motion when the figure enters the scene.
@export var autoplay_motion := ""
@export var autoplay_loop := true
## The expression that is shown. "" = none.
@export var expression := "":
	set(v):
		expression = v
		if _backend != null:
			_backend.set_expression(v)

@export_group("Life")
## Blinks by itself (needs the standard parameters eye_open_left / eye_open_right).
@export var auto_blink := true
@export_range(1.0, 10.0, 0.1) var blink_interval := 4.0
## Slow breathing (standard parameter "breath", 0 to 1).
@export var auto_breath := true
## The eyes and head follow the mouse (standard parameters look_x, look_y, and angle_x, angle_y with look_head_amount).
@export var look_at_mouse := false
@export_range(0.0, 1.0, 0.01) var look_head_amount := 0.5
## Name of an audio bus. Its loudness moves the mouth (standard parameter "mouth_open"). "" = off.
@export var lip_sync_bus := ""
@export_range(0.0, 4.0, 0.01, "or_greater") var lip_sync_gain := 1.0

## False pauses the spring physics (the springs rest). Not saved; the Studio uses it while key shapes are edited.
var physics_enabled := true:
	set(value):
		physics_enabled = value
		if _backend != null:
			_backend.set_physics_enabled(value)

var _backend: PuppeteerBackend
var _error := ""
var _blink_timer := 2.0
var _blink_phase := -1.0
var _breath_time := 0.0
var _motion_was_playing := false
var _pending: Dictionary = {} # values set before the backend existed (scene loading)
var _group_names: Array = []


func _ready() -> void:
	texture_filter = CanvasItem.TEXTURE_FILTER_LINEAR_WITH_MIPMAPS
	if _backend == null:
		_rebuild()
	if not autoplay_motion.is_empty() and not Engine.is_editor_hint():
		play_motion(autoplay_motion, autoplay_loop)


func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE and _backend != null:
		_backend.teardown()


func _rebuild() -> void:
	if _backend != null:
		_backend.teardown()
		_backend = null
	_error = ""
	if data == null:
		update_configuration_warnings()
		return
	_backend = _make_backend(data)
	if _backend == null:
		_error = "No backend for \"%s\". See the Puppeteer README." % data.backend
		push_warning("PuppeteerFigure: " + _error)
		return
	var err := _backend.setup(self, data)
	if err != OK:
		_error = _backend.get_error_text()
		push_warning("PuppeteerFigure: " + _error)
		_backend = null
		return
	_backend.set_physics_enabled(physics_enabled)
	for k: String in _pending:
		_apply_property(k, _pending[k])
	_pending.clear()
	if not expression.is_empty():
		_backend.set_expression(expression)
	notify_property_list_changed()
	update_configuration_warnings()


## Other systems register their backend here (Callable(data) -> PuppeteerBackend). See FORMAT.md.
static var backend_factories := {}


func _make_backend(d: PuppeteerFigureData) -> PuppeteerBackend:
	if d.backend == "puppeteer":
		return PuppeteerRuntime.new()
	if d.backend == "cubism" and not backend_factories.has("cubism"):
		return PuppeteerCubismBackend.new()
	if backend_factories.has(d.backend):
		return (backend_factories[d.backend] as Callable).call(d)
	return null


func _get_configuration_warnings() -> PackedStringArray:
	var out := PackedStringArray()
	if data == null:
		out.append("Set the Data property to an imported figure (a .puppet file).")
	elif not _error.is_empty():
		out.append(_error)
	return out


func _process(delta: float) -> void:
	if _backend == null or not playing:
		return
	delta *= speed_scale
	_auto_behaviours(delta)
	_backend.advance(delta)
	var is_playing := _backend.is_motion_playing()
	if _motion_was_playing and not is_playing:
		motion_finished.emit(_current_motion)
	_motion_was_playing = is_playing


var _current_motion := ""


func _auto_behaviours(delta: float) -> void:
	var std := _backend.get_standard_parameters()
	if auto_blink and std.has("eye_open_left") and std.has("eye_open_right") and not Engine.is_editor_hint():
		_blink_timer -= delta
		if _blink_phase < 0.0 and _blink_timer <= 0.0:
			_blink_phase = 0.0
		if _blink_phase >= 0.0:
			_blink_phase += delta / 0.22
			var v := absf(_blink_phase * 2.0 - 1.0) # 1 -> 0 -> 1
			_backend.set_parameter(std["eye_open_left"], v)
			_backend.set_parameter(std["eye_open_right"], v)
			if _blink_phase >= 1.0:
				_blink_phase = -1.0
				_blink_timer = blink_interval * randf_range(0.6, 1.4)
	if auto_breath and std.has("breath") and not Engine.is_editor_hint():
		_breath_time += delta
		_backend.set_parameter(std["breath"], 0.5 + 0.5 * sin(_breath_time * TAU / 3.6))
	if look_at_mouse and not Engine.is_editor_hint() and is_inside_tree():
		var local := get_local_mouse_position()
		var r := _backend.get_rect()
		var half := maxf(1.0, maxf(r.size.x, r.size.y) * 0.5)
		var look := (local - r.get_center() + Vector2(0, r.size.y * 0.25)) / (half * 1.5)
		look = look.clampf(-1.0, 1.0)
		for pair in [["look_x", look.x], ["look_y", -look.y], ["angle_x", look.x * look_head_amount], ["angle_y", -look.y * look_head_amount]]:
			if std.has(pair[0]):
				var def := _find_parameter(std[pair[0]])
				if def != null:
					_backend.set_parameter(std[pair[0]], lerpf(def.default_value, def.max_value if pair[1] > 0.0 else def.min_value, absf(pair[1])))
	if not lip_sync_bus.is_empty() and std.has("mouth_open") and not Engine.is_editor_hint():
		var bus := AudioServer.get_bus_index(lip_sync_bus)
		if bus >= 0:
			var db := maxf(AudioServer.get_bus_peak_volume_left_db(bus, 0), AudioServer.get_bus_peak_volume_right_db(bus, 0))
			var level := clampf(inverse_lerp(-40.0, -6.0, db), 0.0, 1.0) * lip_sync_gain
			var cur := _backend.get_parameter(std["mouth_open"])
			_backend.set_parameter(std["mouth_open"], lerpf(cur, clampf(level, 0.0, 1.0), clampf(delta * 18.0, 0.0, 1.0)))


func _find_parameter(id: String) -> PuppeteerParameter:
	if _backend == null:
		return null
	for p: PuppeteerParameter in _backend.get_parameters():
		if p.id == id:
			return p
	return null


# ---------------------------------------------------------------------------------------------------------------
# Script interface

func get_backend() -> PuppeteerBackend:
	return _backend


## The parameters of the figure (Array of [PuppeteerParameter]), empty while no figure is loaded.
func get_parameters() -> Array:
	return _backend.get_parameters() if _backend != null else []


func get_parameter(id: String) -> float:
	return _backend.get_parameter(id) if _backend != null else 0.0


func set_parameter(id: String, value: float) -> void:
	if _backend != null:
		_backend.set_parameter(id, value)


func reset_parameters() -> void:
	for p: PuppeteerParameter in get_parameters():
		_backend.set_parameter(p.id, p.default_value)


## Gives the figure new values for its existing key shapes without rebuilding it (see [method PuppeteerBackend.apply_binding_values]).
func apply_binding_values(bindings: Array) -> bool:
	return _backend != null and _backend.apply_binding_values(bindings)


func get_parts() -> Array:
	return _backend.get_parts() if _backend != null else []


func set_part_opacity(id: String, value: float) -> void:
	if _backend != null:
		_backend.set_part_opacity(id, value)


func get_expressions() -> PackedStringArray:
	return _backend.get_expressions() if _backend != null else PackedStringArray()


func get_motions() -> PackedStringArray:
	return _backend.get_motions() if _backend != null else PackedStringArray()


## Plays a motion. Returns its length in seconds, or -1 if the figure has no such motion.
func play_motion(id: String, loop := false) -> float:
	if _backend == null:
		return -1.0
	_current_motion = id
	return _backend.play_motion(id, loop)


func stop_motion() -> void:
	if _backend != null:
		_backend.stop_motion()


func get_hit_areas() -> PackedStringArray:
	return _backend.get_hit_areas() if _backend != null else PackedStringArray()


## Which hit area (for example "head", "body") lies under a point in this node's local space ("" = none).
func get_hit_area_at(local_point: Vector2) -> String:
	return _backend.get_hit_area_at(local_point) if _backend != null else ""


func get_figure_rect() -> Rect2:
	return _backend.get_rect() if _backend != null else Rect2()


func _unhandled_input(event: InputEvent) -> void:
	if _backend == null or Engine.is_editor_hint():
		return
	if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
		var area := get_hit_area_at(get_local_mouse_position())
		if not area.is_empty():
			hit_area_pressed.emit(area, get_local_mouse_position())


# ---------------------------------------------------------------------------------------------------------------
# Inspector: every parameter, motion and expression of the figure is a property

func _get_property_list() -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	if _backend == null:
		return out
	out.append({"name": "Parameters", "type": TYPE_NIL, "usage": PROPERTY_USAGE_GROUP, "hint_string": "parameters/"})
	var groups := {}
	var order: Array = []
	for p: PuppeteerParameter in _backend.get_parameters():
		var g := p.get_group()
		if not groups.has(g):
			groups[g] = []
			order.append(g)
		groups[g].append(p)
	for g: String in order:
		out.append({"name": g, "type": TYPE_NIL, "usage": PROPERTY_USAGE_SUBGROUP, "hint_string": "parameters/"})
		for p: PuppeteerParameter in groups[g]:
			var step := 0.001 if (p.max_value - p.min_value) <= 2.0 else 0.01
			# Only values that differ from the default are stored in the scene file.
			var usage := PROPERTY_USAGE_DEFAULT if not is_equal_approx(_backend.get_parameter(p.id), p.default_value) else PROPERTY_USAGE_EDITOR
			out.append({"name": "parameters/" + p.id, "type": TYPE_FLOAT, "usage": usage,
					"hint": PROPERTY_HINT_RANGE, "hint_string": "%s,%s,%s" % [p.min_value, p.max_value, step]})
	var parts := _backend.get_parts()
	if not parts.is_empty():
		out.append({"name": "Parts", "type": TYPE_NIL, "usage": PROPERTY_USAGE_GROUP, "hint_string": "parts/"})
		for part: Dictionary in parts:
			var part_usage := PROPERTY_USAGE_DEFAULT if not is_equal_approx(_backend.get_part_opacity(String(part["id"])), 1.0) else PROPERTY_USAGE_EDITOR
			out.append({"name": "parts/" + String(part["id"]) + "/opacity", "type": TYPE_FLOAT, "usage": part_usage,
					"hint": PROPERTY_HINT_RANGE, "hint_string": "0,1,0.01"})
	return out


func _get(property: StringName) -> Variant:
	var s := String(property)
	if s.begins_with("parameters/"):
		var id := s.substr(11)
		if _backend != null:
			return _backend.get_parameter(id)
		return _pending.get(s, 0.0)
	if s.begins_with("parts/") and s.ends_with("/opacity"):
		var id := s.substr(6, s.length() - 14)
		if _backend != null:
			return _backend.get_part_opacity(id)
		return _pending.get(s, 1.0)
	return null


func _set(property: StringName, value: Variant) -> bool:
	var s := String(property)
	if s.begins_with("parameters/") or (s.begins_with("parts/") and s.ends_with("/opacity")):
		if _backend == null:
			_pending[s] = value # scene loading: the parameters are known only after the data is set up
		else:
			_apply_property(s, value)
		return true
	return false


func _apply_property(s: String, value: Variant) -> void:
	if s.begins_with("parameters/"):
		_backend.set_parameter(s.substr(11), float(value))
	else:
		_backend.set_part_opacity(s.substr(6, s.length() - 14), float(value))


func _property_can_revert(property: StringName) -> bool:
	var s := String(property)
	return s.begins_with("parameters/") or (s.begins_with("parts/") and s.ends_with("/opacity"))


func _property_get_revert(property: StringName) -> Variant:
	var s := String(property)
	if s.begins_with("parameters/"):
		var p := _find_parameter(s.substr(11))
		return p.default_value if p != null else 0.0
	if s.begins_with("parts/"):
		return 1.0
	return null


func _validate_property(property: Dictionary) -> void:
	if _backend == null:
		return
	if property["name"] == "expression":
		property["hint"] = PROPERTY_HINT_ENUM_SUGGESTION
		property["hint_string"] = ",".join(_backend.get_expressions())
	elif property["name"] == "autoplay_motion":
		property["hint"] = PROPERTY_HINT_ENUM_SUGGESTION
		property["hint_string"] = ",".join(_backend.get_motions())
