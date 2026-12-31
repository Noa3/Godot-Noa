@tool
class_name PuppeteerFramePicture
extends SubViewport
## A figure drawn into a picture: the figure of a document in a pose, framed to fit, optionally with a numbered ring on the place
## of a pinned note. Used for the pictures in a revision request (what the person saw when they pinned the note) and by the take
## preview. Put it in the scene tree (or in a SubViewportContainer) to see it; [method capture] makes a still image.
##
## Editor code: it is not part of an exported game.

const BACKGROUND := Color(0.2, 0.2, 0.2)
const RING := Color(1.0, 0.78, 0.2)

var figure: PuppeteerFigure
## Where the ring is, in figure units; Vector2.INF = none.
var pin_point := Vector2.INF:
	set(value):
		pin_point = value
		_redraw()
## Where the note's arrow ends, in figure units; Vector2.INF = none.
var pin_arrow := Vector2.INF:
	set(value):
		pin_arrow = value
		_redraw()
var pin_number := 0:
	set(value):
		pin_number = value
		_redraw()

## A part of the figure to show instead of the whole figure, in figure units (the origin is the middle of the canvas). Empty = the whole figure.
var focus := Rect2():
	set(value):
		focus = value
		frame()

var _overlay: Node2D
var _background: ColorRect


func _init(document: PuppeteerDocument = null, view_size := Vector2i(512, 512)) -> void:
	size = view_size
	transparent_bg = false
	render_target_update_mode = SubViewport.UPDATE_ALWAYS
	gui_disable_input = true
	handle_input_locally = false
	_background = ColorRect.new()
	_background.color = BACKGROUND
	_background.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_background.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	add_child(_background)
	figure = PuppeteerFigure.new()
	figure.auto_blink = false
	figure.auto_breath = false
	figure.look_at_mouse = false
	add_child(figure)
	_overlay = Node2D.new()
	_overlay.draw.connect(_draw_pin)
	add_child(_overlay)
	size_changed.connect(frame)
	if document != null:
		figure.data = document.make_figure_data()


func _ready() -> void:
	frame()


## Fits the figure into the picture with a margin.
func frame() -> void:
	if figure == null:
		return
	var r := figure.get_figure_rect() if not focus.has_area() else focus
	var s := Vector2(size)
	if r.size.x <= 0.0 or r.size.y <= 0.0:
		figure.position = s * 0.5
		figure.scale = Vector2.ONE
	else:
		var z := minf(s.x / (r.size.x * 1.2), s.y / (r.size.y * 1.2))
		figure.scale = Vector2(z, z)
		figure.position = s * 0.5 - r.get_center() * z
	_redraw()


## Sets sliders; ids the figure does not have are ignored.
func set_pose(pose: Dictionary) -> void:
	for id: String in pose:
		figure.set_parameter(id, float(pose[id]))


## Where a point of the figure is in this picture's pixels.
func figure_to_picture(p: Vector2) -> Vector2:
	return figure.position + p * figure.scale


func _redraw() -> void:
	if _overlay != null:
		_overlay.queue_redraw()


func _draw_pin() -> void:
	if pin_point == Vector2.INF:
		return
	var c := figure_to_picture(pin_point)
	var radius := maxf(10.0, minf(size.x, size.y) * 0.03)
	if pin_arrow != Vector2.INF:
		var tip := figure_to_picture(pin_arrow)
		var dir := (tip - c).normalized()
		var side := Vector2(-dir.y, dir.x)
		var head := radius * 1.1
		_overlay.draw_line(c + dir * radius, tip - dir * head * 0.6, Color(0, 0, 0, 0.7), 7.0)
		_overlay.draw_line(c + dir * radius, tip - dir * head * 0.6, RING, 3.0)
		var tri := PackedVector2Array([tip, tip - dir * head + side * head * 0.5, tip - dir * head - side * head * 0.5])
		_overlay.draw_colored_polygon(tri, RING)
		_overlay.draw_polyline(PackedVector2Array([tri[0], tri[1], tri[2], tri[0]]), Color(0, 0, 0, 0.7), 2.0)
	_overlay.draw_circle(c, radius + 3.0, Color(0, 0, 0, 0.7))
	_overlay.draw_circle(c, radius, RING)
	if pin_number > 0:
		var font := ThemeDB.fallback_font
		var text := str(pin_number)
		var fs := int(radius * 1.2)
		var w := font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, fs)
		_overlay.draw_string(font, c + Vector2(-w.x * 0.5, fs * 0.35), text, HORIZONTAL_ALIGNMENT_LEFT, -1, fs, Color.BLACK)


## A still picture of [param document] in the pose of the note [param note] (a dictionary of the document's "notes"), with a ring
## on its place. [param host] is any node in the scene tree. Returns null where nothing is drawn (headless run, no renderer).
## Call with await.
static func capture(host: Node, document: PuppeteerDocument, note: Dictionary, picture_size := Vector2i(512, 512)) -> Image:
	if document == null or not host.is_inside_tree() or DisplayServer.get_name() == "headless":
		return null
	var view := PuppeteerFramePicture.new(document, picture_size)
	view.render_target_update_mode = SubViewport.UPDATE_ONCE
	view.pin_point = Vector2(float(note["point"][0]), float(note["point"][1]))
	view.pin_number = PuppeteerNotes.number_of(document.document, String(note["id"]))
	if note.has("arrow"):
		view.pin_arrow = Vector2(float(note["arrow"][0]), float(note["arrow"][1]))
	host.add_child(view)
	view.set_pose(PuppeteerNotes.full_pose(document.document, note))
	for i in 3:
		await host.get_tree().process_frame
	view.frame()
	view.render_target_update_mode = SubViewport.UPDATE_ONCE
	await RenderingServer.frame_post_draw
	await RenderingServer.frame_post_draw
	var img := view.get_texture().get_image()
	view.queue_free()
	if img == null or img.is_empty():
		return null
	img.convert(Image.FORMAT_RGB8)
	return img
