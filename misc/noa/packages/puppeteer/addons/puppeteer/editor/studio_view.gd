@tool
class_name PuppeteerStudioView
extends Control
## The middle of the Puppeteer Studio: the figure on a grid, with zoom (mouse wheel), pan (middle mouse button, or left
## button with Space held), a click to pick the mesh under the pointer and an outline of what is selected.
##
## Editor code: it is not part of an exported game.

signal picked(node_id: String)
## In pin mode a click on the figure asks for a note there: the place in figure units and the id of the layer under it ("" if none).
signal pin_placed(point: Vector2, node_id: String)
## A click on an existing pin.
signal pin_clicked(note_id: String)
## In arrow mode the next click on the view says where the selected note's arrow ends (figure units).
signal arrow_placed(point: Vector2)
## The selected handles were dragged by [param delta] (in figure units). [param drag_id] is the same for one drag.
signal handles_dragged(indices: PackedInt32Array, delta: Vector2, drag_id: int)

const MIN_ZOOM := 0.05
const MAX_ZOOM := 16.0
const GRID := 100.0

var figure: PuppeteerFigure
var document: PuppeteerDocument
var selected := ""
var zoom := 1.0
## True once the person zoomed or panned: then a change of the control's size no longer fits the figure again.
var user_view := false
var pan := Vector2.ZERO # where the figure's origin is, in this control's pixels

## Handles: the vertices of a mesh or the control points of a warp, to move them with the mouse. Set [member handle_node] to the
## node id ("" = no handles).
var handle_node := "":
	set(value):
		if value != handle_node:
			handle_selection.clear()
		handle_node = value
		_handle_points = PackedVector2Array()
		_redraw_all()
var handle_selection := {} # index -> true
## Pinned notes shown on the figure: Array of {id, point (figure units), number, selected, done}.
var pins: Array = []:
	set(value):
		pins = value
		_redraw_all()
var pin_mode := false
var arrow_mode := false

var _overlay: Control
var _dragging := false
var _handle_points := PackedVector2Array() # figure space, refreshed every frame while handles are shown
var _handle_drag := false
var _drag_id := 0
var _box_active := false
var _box_from := Vector2.ZERO
var _box_to := Vector2.ZERO


func _init() -> void:
	clip_contents = true
	focus_mode = Control.FOCUS_CLICK
	custom_minimum_size = Vector2(240, 240)
	figure = PuppeteerFigure.new()
	figure.auto_blink = false
	figure.auto_breath = false
	figure.look_at_mouse = false
	add_child(figure)
	# What is drawn over the figure (selection outline, handles) needs a node after the figure: a node draws below its children.
	_overlay = Control.new()
	_overlay.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_overlay.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	_overlay.draw.connect(_draw_overlay)
	add_child(_overlay)


func _ready() -> void:
	resized.connect(_on_resized)
	if pan == Vector2.ZERO:
		pan = size * 0.5
	_apply_view()


func _on_resized() -> void:
	if not user_view and is_inside_tree():
		frame_figure()
	else:
		_redraw_all()


func _process(_delta: float) -> void:
	if not visible:
		return
	if handle_node != "":
		var fresh := _current_handle_points()
		if fresh != _handle_points:
			_handle_points = fresh
			_redraw_all()
	elif selected != "":
		_redraw_all()


func _current_handle_points() -> PackedVector2Array:
	var backend := figure.get_backend() as PuppeteerRuntime
	if backend == null or handle_node == "":
		return PackedVector2Array()
	return backend.map_to_figure(handle_node, backend.get_local_points(handle_node))


func get_handle_points() -> PackedVector2Array:
	return _current_handle_points()


## What to add to the stored points so that the points [param indices] move by [param delta] on screen, taking the parents (parts
## and warps in their current pose) into account.
func to_local_deltas(indices: PackedInt32Array, delta: Vector2) -> PackedVector2Array:
	var out := PackedVector2Array()
	var backend := figure.get_backend() as PuppeteerRuntime
	if backend == null or handle_node == "":
		return out
	backend.advance(0.0) # parents may be waiting to be evaluated after a rebuild
	var local := backend.get_local_points(handle_node)
	var base := PackedVector2Array()
	var step_x := PackedVector2Array()
	var step_y := PackedVector2Array()
	for i in indices:
		base.append(local[i])
		step_x.append(local[i] + Vector2(1, 0))
		step_y.append(local[i] + Vector2(0, 1))
	var f0 := backend.map_to_figure(handle_node, base)
	var fx := backend.map_to_figure(handle_node, step_x)
	var fy := backend.map_to_figure(handle_node, step_y)
	for k in indices.size():
		var cx := fx[k] - f0[k]
		var cy := fy[k] - f0[k]
		var det := cx.x * cy.y - cx.y * cy.x
		if absf(det) < 0.000001:
			out.append(delta)
		else:
			out.append(Vector2((delta.x * cy.y - delta.y * cy.x) / det, (cx.x * delta.y - cx.y * delta.x) / det))
	return out


func _redraw_all() -> void:
	queue_redraw()
	if _overlay != null:
		_overlay.queue_redraw()


func set_selected(id: String) -> void:
	selected = id
	_redraw_all()


## Fits the figure into the control.
func frame_figure() -> void:
	user_view = false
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
	_redraw_all()


func _gui_input(event: InputEvent) -> void:
	if event is InputEventMouseButton:
		var mb := event as InputEventMouseButton
		if mb.pressed and (mb.button_index == MOUSE_BUTTON_WHEEL_UP or mb.button_index == MOUSE_BUTTON_WHEEL_DOWN):
			var factor := 1.15 if mb.button_index == MOUSE_BUTTON_WHEEL_UP else 1.0 / 1.15
			var new_zoom := clampf(zoom * factor, MIN_ZOOM, MAX_ZOOM)
			var f := screen_to_figure(mb.position) # the point under the pointer stays under it
			zoom = new_zoom
			user_view = true
			pan = mb.position - f * zoom
			_apply_view()
			accept_event()
		elif mb.button_index == MOUSE_BUTTON_MIDDLE or (mb.button_index == MOUSE_BUTTON_LEFT and Input.is_key_pressed(KEY_SPACE)):
			_dragging = mb.pressed
			accept_event()
		elif mb.button_index == MOUSE_BUTTON_LEFT and mb.pressed:
			grab_focus()
			var hit_pin := _pin_at(mb.position)
			if arrow_mode:
				arrow_placed.emit(screen_to_figure(mb.position))
			elif hit_pin != "":
				pin_clicked.emit(hit_pin)
			elif pin_mode and handle_node == "":
				pin_placed.emit(screen_to_figure(mb.position), pick_at(mb.position))
			elif handle_node != "":
				_press_in_handle_mode(mb)
			else:
				picked.emit(pick_at(mb.position))
			accept_event()
		elif mb.button_index == MOUSE_BUTTON_LEFT and not mb.pressed:
			_handle_drag = false
			_dragging = false
			if _box_active:
				_finish_box(mb.shift_pressed)
			accept_event()
	elif event is InputEventMouseMotion:
		var mm := event as InputEventMouseMotion
		if _dragging:
			pan += mm.relative
			user_view = true
			_apply_view()
			accept_event()
		elif _handle_drag and not handle_selection.is_empty():
			var picked_indices := PackedInt32Array()
			for i: int in handle_selection:
				picked_indices.append(i)
			handles_dragged.emit(picked_indices, mm.relative / zoom, _drag_id)
			accept_event()
		elif _box_active:
			_box_to = mm.position
			_redraw_all()
			accept_event()


func _press_in_handle_mode(mb: InputEventMouseButton) -> void:
	_handle_points = _current_handle_points()
	var best := -1
	var best_d := 9.0 # pixels
	for i in _handle_points.size():
		var d := figure_to_screen(_handle_points[i]).distance_to(mb.position)
		if d < best_d:
			best_d = d
			best = i
	if best >= 0:
		if mb.shift_pressed:
			if handle_selection.has(best):
				handle_selection.erase(best)
			else:
				handle_selection[best] = true
		elif not handle_selection.has(best):
			handle_selection.clear()
			handle_selection[best] = true
		if handle_selection.has(best):
			_handle_drag = true
			_drag_id += 1
	else:
		_box_active = true
		_box_from = mb.position
		_box_to = mb.position
	_redraw_all()


func _finish_box(additive: bool) -> void:
	_box_active = false
	var box := Rect2(_box_from, Vector2.ZERO).expand(_box_to)
	if box.size.length() < 4.0:
		if not additive:
			handle_selection.clear()
		picked.emit(pick_at(_box_to))
	else:
		if not additive:
			handle_selection.clear()
		for i in _handle_points.size():
			if box.has_point(figure_to_screen(_handle_points[i])):
				handle_selection[i] = true
	_redraw_all()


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


const PIN_RADIUS := 11.0


## The id of the pin under a point of this control ("" if none; the one drawn last wins).
func _pin_at(screen_point: Vector2) -> String:
	var found := ""
	for p: Dictionary in pins:
		if figure_to_screen(p["point"]).distance_to(screen_point) <= PIN_RADIUS:
			found = String(p["id"])
	return found


func _draw_pins() -> void:
	var font := ThemeDB.fallback_font
	for p: Dictionary in pins:
		var c := figure_to_screen(p["point"])
		var done: bool = p.get("done", false)
		var fill := Color(0.45, 0.8, 0.5) if done else Color(1.0, 0.78, 0.3)
		if p.get("arrow", Vector2.INF) != Vector2.INF:
			var tip := figure_to_screen(p["arrow"])
			var dir := (tip - c).normalized()
			var side := Vector2(-dir.y, dir.x)
			_overlay.draw_line(c + dir * PIN_RADIUS, tip - dir * 8.0, Color(0, 0, 0, 0.5), 5.0)
			_overlay.draw_line(c + dir * PIN_RADIUS, tip - dir * 8.0, Color(1.0, 0.78, 0.3), 2.5)
			_overlay.draw_colored_polygon(PackedVector2Array([tip, tip - dir * 13.0 + side * 7.0, tip - dir * 13.0 - side * 7.0]), Color(1.0, 0.78, 0.3))
		_overlay.draw_circle(c, PIN_RADIUS + (3.0 if p.get("selected", false) else 0.0), Color(0, 0, 0, 0.45))
		_overlay.draw_circle(c, PIN_RADIUS - 1.0, fill)
		var text := str(p["number"])
		var w := font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, 13).x
		_overlay.draw_string(font, c + Vector2(-w * 0.5, 5.0), text, HORIZONTAL_ALIGNMENT_LEFT, -1, 13, Color(0.1, 0.1, 0.1))


func _draw_overlay() -> void:
	_draw_pins()
	_draw_handles()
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
			_overlay.draw_polyline(PackedVector2Array([a, b, c, a]), Color(gold, 0.8), 1.0)
	elif node["type"] == "warp":
		var r: Array = node["rect"]
		_overlay.draw_rect(Rect2(figure_to_screen(Vector2(r[0], r[1])), Vector2(r[2], r[3]) * zoom), gold, false, 2.0)
	elif node["type"] == "curve":
		var ctrl := backend.map_to_figure(selected, backend.get_local_points(selected))
		var line := PackedVector2Array()
		for p in ctrl:
			line.append(figure_to_screen(p))
		if line.size() >= 2:
			_overlay.draw_polyline(line, gold, 2.0)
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
			_overlay.draw_rect(Rect2(figure_to_screen(box.position), box.size * zoom), gold, false, 2.0)


func _meshes_below(id: String) -> Array:
	var out := []
	for n: Dictionary in document.children_of(id):
		if n["type"] == "mesh":
			out.append(n["id"])
		else:
			out.append_array(_meshes_below(n["id"]))
	return out


func _draw_handles() -> void:
	if handle_node == "":
		return
	for i in _handle_points.size():
		var p := figure_to_screen(_handle_points[i])
		if handle_selection.has(i):
			_overlay.draw_rect(Rect2(p - Vector2(4, 4), Vector2(8, 8)), Color(1.0, 0.78, 0.3))
		else:
			_overlay.draw_rect(Rect2(p - Vector2(3, 3), Vector2(6, 6)), Color(0.35, 0.8, 1.0))
	if _box_active:
		var box := Rect2(_box_from, Vector2.ZERO).expand(_box_to)
		_overlay.draw_rect(box, Color(1, 1, 1, 0.12))
		_overlay.draw_rect(box, Color(1, 1, 1, 0.6), false)
