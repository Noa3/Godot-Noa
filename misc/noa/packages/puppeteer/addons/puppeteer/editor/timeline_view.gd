@tool
class_name PuppeteerTimelineView
extends Control
## Draws the curves of one motion over time (each curve scaled to its slider's range) with a playhead that can be dragged.
## Editor code: it is not part of an exported game.

signal time_changed(time: float)

var motion := {}
var ranges := {} # slider id -> Vector2(min, max)
var time := 0.0:
	set(v):
		time = v
		queue_redraw()
## A section of the motion marked for repeating, in seconds (x = from, y = to); Vector2(-1, -1) = none. Only a mark for the preview.
var section := Vector2(-1.0, -1.0):
	set(v):
		section = v
		queue_redraw()
var selected_param := "":
	set(v):
		selected_param = v
		queue_redraw()

const MARGIN := 6.0


func _init() -> void:
	custom_minimum_size = Vector2(0, 110)
	mouse_filter = Control.MOUSE_FILTER_STOP


## The colour of the curve of slider [param pid] (the lists of the motion panel use it for their dots).
static func color_of(pid: String, alpha := 1.0) -> Color:
	return Color.from_hsv(float(pid.hash() % 360) / 360.0, 0.55, 1.0, alpha)


func set_motion(m: Dictionary, slider_ranges: Dictionary) -> void:
	motion = m
	ranges = slider_ranges
	time = clampf(time, 0.0, _duration())
	queue_redraw()


func _duration() -> float:
	return maxf(float(motion.get("duration", 1.0)), 0.01)


func _x_of(t: float) -> float:
	return MARGIN + (size.x - 2.0 * MARGIN) * t / _duration()


func _y_of(v: float, r: Vector2) -> float:
	var f := (v - r.x) / maxf(r.y - r.x, 0.00001)
	return size.y - MARGIN - (size.y - 2.0 * MARGIN) * clampf(f, 0.0, 1.0)


func _draw() -> void:
	draw_rect(Rect2(Vector2.ZERO, size), Color(0.1, 0.1, 0.12))
	if motion.is_empty():
		return
	var dur := _duration()
	if section.y > section.x and section.x >= 0.0:
		draw_rect(Rect2(_x_of(section.x), 0.0, _x_of(minf(section.y, dur)) - _x_of(section.x), size.y), Color(1.0, 0.78, 0.3, 0.14))
		draw_line(Vector2(_x_of(section.x), 0.0), Vector2(_x_of(section.x), size.y), Color(1.0, 0.78, 0.3, 0.6), 1.0)
		draw_line(Vector2(_x_of(minf(section.y, dur)), 0.0), Vector2(_x_of(minf(section.y, dur)), size.y), Color(1.0, 0.78, 0.3, 0.6), 1.0)
	var step := 0.5 if dur <= 5.0 else 1.0
	var t := 0.0
	while t <= dur + 0.0001:
		var x := _x_of(t)
		draw_line(Vector2(x, 0), Vector2(x, size.y), Color(1, 1, 1, 0.07))
		t += step
	for c: Dictionary in motion.get("curves", []):
		var pid := String(c["param"])
		var r: Vector2 = ranges.get(pid, Vector2(-1, 1))
		var chosen := pid == selected_param
		var col := color_of(pid, 1.0 if chosen or selected_param == "" else 0.3)
		var pts := PackedVector2Array()
		var n := 48
		for i in n + 1:
			var tt := dur * i / n
			pts.append(Vector2(_x_of(tt), _y_of(PuppeteerAnimEdits.sample(motion, pid, tt), r)))
		draw_polyline(pts, col, 3.0 if chosen else 1.5)
		for k: Array in c["keys"]:
			draw_circle(Vector2(_x_of(float(k[0])), _y_of(float(k[1]), r)), 4.5 if chosen else 3.0, col)
	var px := _x_of(time)
	draw_line(Vector2(px, 0), Vector2(px, size.y), Color(1.0, 0.78, 0.3), 2.0)


func _gui_input(e: InputEvent) -> void:
	var pressed: bool = (e is InputEventMouseButton and e.button_index == MOUSE_BUTTON_LEFT and e.pressed) or \
			(e is InputEventMouseMotion and (e.button_mask & MOUSE_BUTTON_MASK_LEFT) != 0)
	if pressed and not motion.is_empty():
		var x: float = e.position.x
		time = clampf((x - MARGIN) / maxf(size.x - 2.0 * MARGIN, 1.0) * _duration(), 0.0, _duration())
		time_changed.emit(time)
		accept_event()
