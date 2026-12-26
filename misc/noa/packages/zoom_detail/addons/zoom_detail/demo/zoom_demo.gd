extends Node3D
## Demo: mouse wheel zooms stepless between 1 m and a single fibre or cell. Tab switches fabric and skin, drag with the
## left button moves the focus, R resets.

const MAX_PIXEL := 1.0e-3

var _surface: ZoomSurface
var _camera: Camera3D
var _label: Label
var _log_f := log(MAX_PIXEL)
var _u := 0.5037
var _v := 0.5021


func _ready() -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.05, 0.05, 0.06)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.55, 0.6, 0.7)
	env.ambient_light_energy = 0.5
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var light := DirectionalLight3D.new()
	light.rotation_degrees = Vector3(-35, 40, 0)
	light.light_energy = 2.2
	add_child(light)
	_camera = Camera3D.new()
	add_child(_camera)
	_surface = ZoomSurface.new()
	add_child(_surface)
	var canvas := CanvasLayer.new()
	add_child(canvas)
	_label = Label.new()
	_label.position = Vector2(12, 8)
	canvas.add_child(_label)
	_set_kind(ZoomSurface.Kind.FABRIC)


func _set_kind(kind: ZoomSurface.Kind) -> void:
	_surface.kind = kind
	_log_f = maxf(_log_f, log(ZoomSurface.MIN_PIXEL_SIZE[kind]))
	if kind == ZoomSurface.Kind.FABRIC:
		_surface.mesh = ZoomDemoMeshes.cloth()
		_surface.uv_scale_m = 0.4
	else:
		_surface.mesh = ZoomDemoMeshes.skin()
		_surface.uv_scale_m = 0.3
	_apply()


func _apply() -> void:
	var f := exp(_log_f)
	var h := float(get_viewport().get_visible_rect().size.y)
	var plan := ZoomSurface.plan_zoom(f, h)
	_camera.set_perspective(plan.y, plan.x * 0.05, plan.x * 20.0 + 1.0)
	_camera.transform = Transform3D.IDENTITY
	_surface.frame_focus(_camera, _u, _v, plan.x, 25.0)
	_label.text = "pixel size %s   view width %s\nwheel: zoom   Tab: fabric/skin   left drag: move   R: reset" % [
		_format_length(f), _format_length(f * get_viewport().get_visible_rect().size.x)]


func _format_length(m: float) -> String:
	if m >= 1.0e-2:
		return "%.1f cm" % (m * 100.0)
	if m >= 1.0e-3:
		return "%.2f mm" % (m * 1.0e3)
	if m >= 1.0e-6:
		return "%.2f µm" % (m * 1.0e6)
	return "%.1f nm" % (m * 1.0e9)


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseButton and event.pressed:
		if event.button_index == MOUSE_BUTTON_WHEEL_UP:
			_log_f = maxf(_log_f - 0.12, log(ZoomSurface.MIN_PIXEL_SIZE[_surface.kind]))
			_apply()
		elif event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			_log_f = minf(_log_f + 0.12, log(MAX_PIXEL))
			_apply()
	elif event is InputEventMouseMotion and event.button_mask & MOUSE_BUTTON_MASK_LEFT:
		# The moved distance is a fraction of the visible width, so the drag follows the cursor at every zoom.
		var span := exp(_log_f) * float(get_viewport().get_visible_rect().size.x)
		var scale_m := _surface.uv_scale_m
		_u = clampf(_u - event.relative.x / float(get_viewport().get_visible_rect().size.x) * span / scale_m, 0.02, 0.98)
		_v = clampf(_v - event.relative.y / float(get_viewport().get_visible_rect().size.x) * span / scale_m, 0.02, 0.98)
		_apply()
	elif event is InputEventKey and event.pressed:
		if event.keycode == KEY_TAB:
			_set_kind(ZoomSurface.Kind.SKIN if _surface.kind == ZoomSurface.Kind.FABRIC else ZoomSurface.Kind.FABRIC)
		elif event.keycode == KEY_R:
			_log_f = log(MAX_PIXEL)
			_u = 0.5037
			_v = 0.5021
			_apply()
