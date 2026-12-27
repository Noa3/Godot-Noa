class_name PuppeteerParameter
extends RefCounted
## One slider of a figure: what the Inspector, scripts and the AnimationPlayer see. The same description is used for
## figures of Puppeteer's own format and for models played through another backend (for example Live2D Cubism).

## Stable id. The property of the figure node is "parameters/<id>".
var id := ""
## Name shown to people. Empty = made from the id.
var display_name := ""
## Group in the Inspector (for example "Head", "Eyes"). Empty = "General".
var group := ""
var min_value := 0.0
var max_value := 1.0
var default_value := 0.0
## true = the value wraps around between min and max (angles).
var repeat := false


func _init(p_id := "", p_min := 0.0, p_max := 1.0, p_default := 0.0, p_group := "", p_name := "") -> void:
	id = p_id
	min_value = p_min
	max_value = p_max
	default_value = p_default
	group = p_group
	display_name = p_name


func get_display_name() -> String:
	return display_name if not display_name.is_empty() else id.capitalize()


func get_group() -> String:
	return group if not group.is_empty() else "General"


func clamp_value(v: float) -> float:
	if repeat and max_value > min_value:
		return min_value + fposmod(v - min_value, max_value - min_value)
	return clampf(v, min_value, max_value)
