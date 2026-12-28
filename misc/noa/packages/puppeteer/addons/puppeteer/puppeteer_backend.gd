class_name PuppeteerBackend
extends RefCounted
## The one interface every kind of figure is played through. [PuppeteerFigure] only talks to this class, so the
## Inspector, scripts and the AnimationPlayer work the same for Puppeteer's own figures ([PuppeteerRuntime]) and for
## models of another system that a backend wraps (see formats/README.md).
##
## A backend owns the picture: [method setup] gets the node it has to draw into or add children to,
## [method teardown] removes everything again.

signal changed_visuals

## Called once with the host node. Returns OK, or an error with the reason in [method get_error_text].
func setup(_host: Node2D, _data: Resource) -> Error:
	return ERR_UNAVAILABLE


func teardown() -> void:
	pass


func get_error_text() -> String:
	return ""


## Short name of the backend, shown in the Inspector ("Puppeteer", "Live2D Cubism").
func get_backend_name() -> String:
	return ""


## All parameters (Array of [PuppeteerParameter]) in the order the model gives them.
func get_parameters() -> Array:
	return []


func get_parameter(_id: String) -> float:
	return 0.0


func set_parameter(_id: String, _value: float) -> void:
	pass


func has_parameter(_id: String) -> bool:
	return false


## Parts (things that can be shown or hidden): Array of Dictionary { id, name }.
func get_parts() -> Array:
	return []


func get_part_opacity(_id: String) -> float:
	return 1.0


func set_part_opacity(_id: String, _value: float) -> void:
	pass


## Expressions: Array of String ids. [method set_expression] with "" switches it off.
func get_expressions() -> PackedStringArray:
	return PackedStringArray()


func set_expression(_id: String) -> void:
	pass


## Motions (animations of parameters): ids. [method play_motion] returns the length in seconds, -1 if unknown.
func get_motions() -> PackedStringArray:
	return PackedStringArray()


func play_motion(_id: String, _loop := false) -> float:
	return -1.0


func stop_motion() -> void:
	pass


func is_motion_playing() -> bool:
	return false


## Hit areas (clickable regions of the figure): ids.
func get_hit_areas() -> PackedStringArray:
	return PackedStringArray()


## Returns the id of the hit area at a point in the figure's local space, or "".
func get_hit_area_at(_point: Vector2) -> String:
	return ""


## Rectangle the figure covers in local space (used for the editor box and for culling).
func get_rect() -> Rect2:
	return Rect2()


## Turns the spring physics off and on (the Studio pauses it while key shapes are edited, so a point does not swing away under
## the mouse). Off means the springs are at rest. Backends without physics of their own ignore it.
func set_physics_enabled(_on: bool) -> void:
	pass


## Takes new values for existing key shapes ([param bindings] is the figure document's "bindings" array) without rebuilding the
## figure; the Studio uses it while a point is dragged. Returns false if the key shapes differ in more than their values (other
## nodes, sliders or key positions), or if the backend cannot do it: the caller then rebuilds the figure.
func apply_binding_values(_bindings: Array) -> bool:
	return false


## Moves time forward: motions, expressions, physics, then the picture is updated.
func advance(_delta: float) -> void:
	pass


## Names the parameters of the usual behaviors ("eye_open_left", "mouth_open", "look_x", ...) that this model
## has, so blinking, looking at the mouse and lip sync work without per-model setup. Dictionary standard name -> id.
func get_standard_parameters() -> Dictionary:
	return {}


func get_info() -> Dictionary:
	return {}
