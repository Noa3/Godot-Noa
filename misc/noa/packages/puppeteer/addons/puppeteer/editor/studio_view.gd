@tool
class_name PuppeteerStudioView
extends Control
## The middle of the Puppeteer Studio: the figure on a grid, with zoom (mouse wheel), pan (middle mouse button, or left
## button with Space held), a click to pick the mesh under the pointer and an outline of what is selected.
##
## Editor code: it is not part of an exported game.

signal picked(node_id: String)

const MIN_ZOOM := 0.05
const MAX_ZOOM := 16.0
const GRID := 100.0

var figure: PuppeteerFigure
var document: PuppeteerDocument
var selected := ""
var zoom := 1.0
var pan := Vector2.ZERO # where the figure's origin is, in this control's pixels

var _dragging := false


func _init() -> void:
	clip_contents = true
	focus_mode = Control.FOCUS_CLICK
	custom_minimum_size = Vector2(240, 240)
	figure = PuppeteerFigure.new()
	figure.auto_blink = false
	figure.auto_breath = false
	figure.look_at_mouse = false
	add_child(figure)


func _ready() -> void:
	resized.connect(queue_redraw)
	if pan == Vector2.ZERO:
		pan = size * 0.5
	_apply_view()


func _process(_delta: float) -> void:
	if visible and selected != "":
		queue_redraw()


func set_selected(id: String) -> void:
	selected = id
	queue_redraw()


## Fits the figure into the control.
func frame_figure() -> void:
	var r := figure.get_figure_rect()
	if r.size.x <= 0.0 or r.size.y <= 0.0:
		zoom = 1.0
		pan = size * 0.5
	else:
		zoom = clampf(minf(size.x / (r.size.x * 1.15), size.y / (r.size.y * 1.15)), MIN_ZOOM, MAX_ZOOM)
		pan = size * 0.5 - r.get_center() * zoom
	_apply_view()


func screen_to_figure(p: Vector2) -> Vector2:
	return (p - pan) / zoom


func figure_to_screen(p: Vector2) -> Vector2:
	return p * zoom + pan


func _apply_view() -> void:
	figure.position = pan
	figure.scale = Vector2(zoom, zoom)
	queue_redraw()


func _gui_input(event: InputEvent) -> void:
	if event is InputEventMouseButton:
		var mb := event as InputEventMouseButton
		if mb.pressed and (mb.button_index == MOUSE_BUTTON_WHEEL_UP or mb.button_index == MOUSE_BUTTON_WHEEL_DOWN):
			var factor := 1.15 if mb.button_index == MOUSE_BUTTON_WHEEL_UP else 1.0 / 1.15
			var new_zoom := clampf(zoom * factor, MIN_ZOOM, MAX_ZOOM)
			var f := screen_to_figure(mb.position) # the point under the pointer stays under it
			zoom = new_zoom
			pan = mb.position - f * zoom
			_apply_view()
			accept_event()
		elif mb.button_index == MOUSE_BUTTON_MIDDLE or (mb.button_index == MOUSE_BUTTON_LEFT and Input.is_key_pressed(KEY_SPACE)):
			_dragging = mb.pressed
			accept_event()
		elif mb.button_index == MOUSE_BUTTON_LEFT and mb.pressed:
			grab_focus()
			picked.emit(pick_at(mb.position))
			accept_event()
	elif event is InputEventMouseMotion and _dragging:
		pan += (event as InputEventMouseMotion).relative
		_apply_view()
		accept_event()


## The id of the visible mesh drawn on top at a point of this control ("" if none).
func pick_at(screen_point: Vector2) -> String:
	if document == null:
		return ""
	var local := screen_to_figure(screen_point)
	var backend := figure.get_backend() as PuppeteerRuntime
	if backend == null:
		return ""
	var meshes: Array = []
	for n: Dictionary in document.document.get("nodes", []):
		if n["type"] == "mesh" and not bool(n.get("hidden", false)) and not bool(n.get("mask_only", false)):
			meshes.append(n)
	meshes.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return int(a.get("draw_order", 0)) > int(b.get("draw_order", 0)))
	for n: Dictionary in meshes:
		var v := backend.get_mesh_vertices(n["id"])
		var idx: Array = n["indices"]
		for t in range(0, idx.size(), 3):
			if v.size() > maxi(int(idx[t]), maxi(int(idx[t + 1]), int(idx[t + 2]))) and _in_triangle(local, v[int(idx[t])], v[int(idx[t + 1])], v[int(idx[t + 2])]):
				return n["id"]
	return ""


static func _in_triangle(p: Vector2, a: Vector2, b: Vector2, c: Vector2) -> bool:
	var d1 := (p - b).cross(a - b)
	var d2 := (p - c).cross(b - c)
	var d3 := (p - a).cross(c - a)
	return not ((d1 < 0.0 or d2 < 0.0 or d3 < 0.0) and (d1 > 0.0 or d2 > 0.0 or d3 > 0.0))


func _draw() -> void:
	draw_rect(Rect2(Vector2.ZERO, size), Color(0.13, 0.14, 0.16))
	var step := GRID
	while step * zoom < 24.0:
		step *= 5.0
	var top_left := screen_to_figure(Vector2.ZERO)
	var bottom_right := screen_to_figure(size)
	var x := floorf(top_left.x / step) * step
	while x <= bottom_right.x:
		var sx := figure_to_screen(Vector2(x, 0.0)).x
		draw_line(Vector2(sx, 0.0), Vector2(sx, size.y), Color(1, 1, 1, 0.14 if absf(x) > 0.1 else 0.45))
		x += step
	var y := floorf(top_left.y / step) * step
	while y <= bottom_right.y:
		var sy := figure_to_screen(Vector2(0.0, y)).y
		draw_line(Vector2(0.0, sy), Vector2(size.x, sy), Color(1, 1, 1, 0.14 if absf(y) > 0.1 else 0.45))
		y += step
	if document == null or selected == "":
		return
	var backend := figure.get_backend() as PuppeteerRuntime
	if backend == null:
		return
	var node := document.find_node(selected)
	if node.is_empty():
		return
	var gold := Color(1.0, 0.78, 0.3)
	if node["type"] == "mesh":
		var v := backend.get_mesh_vertices(selected)
		var idx: Array = node["indices"]
		for t in range(0, idx.size(), 3):
			if v.size() <= maxi(int(idx[t]), maxi(int(idx[t + 1]), int(idx[t + 2]))):
				break
			var a := figure_to_screen(v[int(idx[t])])
			var b := figure_to_screen(v[int(idx[t + 1])])
			var c := figure_to_screen(v[int(idx[t + 2])])
			draw_polyline(PackedVector2Array([a, b, c, a]), Color(gold, 0.8), 1.0)
	elif node["type"] == "warp":
		var r: Array = node["rect"]
		draw_rect(Rect2(figure_to_screen(Vector2(r[0], r[1])), Vector2(r[2], r[3]) * zoom), gold, false, 2.0)
	else:
		var box := Rect2()
		var first := true
		for mesh_id in _meshes_below(selected):
			for p in backend.get_mesh_vertices(mesh_id):
				if first:
					box = Rect2(p, Vector2.ZERO)
					first = false
				else:
					box = box.expand(p)
		if not first:
			draw_rect(Rect2(figure_to_screen(box.position), box.size * zoom), gold, false, 2.0)


func _meshes_below(id: String) -> Array:
	var out := []
	for n: Dictionary in document.children_of(id):
		if n["type"] == "mesh":
			out.append(n["id"])
		else:
			out.append_array(_meshes_below(n["id"]))
	return out
