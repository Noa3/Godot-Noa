@tool
extends EditorPlugin
## Registers the soft body settings in the project settings (Noa > Soft Body) and adds the paint tool
## for soft regions: select a SoftRegion3D, switch on "Paint Soft Region" in the 3D toolbar and paint on
## the character with the left mouse button. The nodes work without the plugin; it only makes the
## settings and the tool visible.

var _tool := SoftPaintTool.new()
var _region: SoftRegion3D
var _bar: HBoxContainer
var _paint_button: CheckButton
var _mode_box: OptionButton
var _radius_slider: HSlider
var _strength_slider: HSlider
var _overlay: MeshInstance3D
var _stroking := false
var _stroke_before: Array = []
var _overlay_dirty := false
var _overlay_timer := 0.0


func _enable_plugin() -> void:
	SoftSettings.register_project_settings()


func _enter_tree() -> void:
	SoftSettings.register_project_settings()
	set_process(true)
	_bar = HBoxContainer.new()
	_bar.visible = false
	_paint_button = CheckButton.new()
	_paint_button.text = "Paint Soft Region"
	_paint_button.tooltip_text = "Paint where the selected soft region is soft. Left mouse button paints, the brush mode sets what happens."
	_paint_button.toggled.connect(_on_paint_toggled)
	_bar.add_child(_paint_button)
	_mode_box = OptionButton.new()
	_mode_box.add_item("Add", SoftRegionMask.PaintMode.ADD)
	_mode_box.add_item("Erase", SoftRegionMask.PaintMode.ERASE)
	_mode_box.add_item("Smooth", SoftRegionMask.PaintMode.SMOOTH)
	_mode_box.item_selected.connect(func(index: int) -> void: _tool.mode = _mode_box.get_item_id(index) as SoftRegionMask.PaintMode)
	_bar.add_child(_mode_box)
	_radius_slider = _make_slider("Radius", 0.005, 0.5, 0.05, func(value: float) -> void: _tool.radius = value)
	_strength_slider = _make_slider("Strength", 0.02, 1.0, 0.5, func(value: float) -> void: _tool.strength = value)
	var fill := Button.new()
	fill.text = "Fill"
	fill.tooltip_text = "Make the whole mesh soft (then erase what should stay hard)."
	fill.pressed.connect(func() -> void: _replace_surfaces(func(mask: SoftRegionMask) -> void: mask.fill(1.0)))
	_bar.add_child(fill)
	var clear := Button.new()
	clear.text = "Clear"
	clear.tooltip_text = "Remove all paint from the selected region."
	clear.pressed.connect(func() -> void: _replace_surfaces(func(mask: SoftRegionMask) -> void: mask.fill(0.0)))
	_bar.add_child(clear)
	add_control_to_container(CONTAINER_SPATIAL_EDITOR_MENU, _bar)


func _exit_tree() -> void:
	_remove_overlay()
	if _bar != null:
		remove_control_from_container(CONTAINER_SPATIAL_EDITOR_MENU, _bar)
		_bar.queue_free()
		_bar = null


func _make_slider(title: String, low: float, high: float, value: float, on_change: Callable) -> HSlider:
	var label := Label.new()
	label.text = title
	_bar.add_child(label)
	var slider := HSlider.new()
	slider.min_value = low
	slider.max_value = high
	slider.step = 0.005
	slider.value = value
	slider.custom_minimum_size = Vector2(80, 0)
	slider.value_changed.connect(on_change)
	on_change.call(value)
	_bar.add_child(slider)
	return slider


func _handles(object: Object) -> bool:
	return object is SoftRegion3D


func _edit(object: Object) -> void:
	_region = object as SoftRegion3D
	_remove_overlay()
	if _region == null:
		_paint_button.button_pressed = false
		return
	if _paint_button.button_pressed:
		_start_painting()


func _make_visible(visible: bool) -> void:
	if _bar != null:
		_bar.visible = visible
	if not visible:
		_paint_button.button_pressed = false
		_remove_overlay()


func _on_paint_toggled(pressed: bool) -> void:
	if pressed and _region != null:
		_start_painting()
	else:
		_remove_overlay()


func _start_painting() -> void:
	if not _tool.begin(_region):
		push_warning("Soft Body Kit: " + _tool.problem)
		_paint_button.set_pressed_no_signal(false)
		return
	_rebuild_overlay()


func _rebuild_overlay() -> void:
	_remove_overlay()
	if _tool.mesh_instance == null:
		return
	_overlay = MeshInstance3D.new()
	_overlay.name = "SoftPaintOverlay"
	_overlay.mesh = _tool.make_overlay()
	_overlay.material_override = SoftPaintTool.make_overlay_material()
	_overlay.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	# Not owned, so it is never saved into the scene.
	_tool.mesh_instance.add_child(_overlay, false, Node.INTERNAL_MODE_BACK)


func _remove_overlay() -> void:
	if _overlay != null and is_instance_valid(_overlay):
		_overlay.queue_free()
	_overlay = null


func _forward_3d_gui_input(camera: Camera3D, event: InputEvent) -> int:
	if not _paint_button.button_pressed or _region == null or _region.mask == null:
		return AFTER_GUI_INPUT_PASS
	var button := event as InputEventMouseButton
	if button != null and button.button_index == MOUSE_BUTTON_LEFT:
		if button.pressed:
			_stroking = true
			_stroke_before = _snapshot()
			_paint(camera, button.position)
		elif _stroking:
			_stroking = false
			_commit_stroke()
		return AFTER_GUI_INPUT_STOP
	var motion := event as InputEventMouseMotion
	if motion != null and _stroking:
		_paint(camera, motion.position)
		return AFTER_GUI_INPUT_STOP
	return AFTER_GUI_INPUT_PASS


func _paint(camera: Camera3D, position: Vector2) -> void:
	if _tool.dab_ray(camera.project_ray_origin(position), camera.project_ray_normal(position)) > 0:
		_overlay_dirty = true


func _process(delta: float) -> void:
	_overlay_timer += delta
	if _overlay_dirty and _overlay_timer > 0.08 and _overlay != null:
		_overlay_dirty = false
		_overlay_timer = 0.0
		_overlay.mesh = _tool.make_overlay()


func _snapshot() -> Array:
	var copy: Array = []
	for surface in _region.mask.surfaces:
		copy.append(surface.duplicate())
	return copy


func _commit_stroke() -> void:
	var after := _snapshot()
	var undo_redo := get_undo_redo()
	undo_redo.create_action("Paint soft region")
	undo_redo.add_do_method(self, "_set_surfaces", _region.mask, after)
	undo_redo.add_undo_method(self, "_set_surfaces", _region.mask, _stroke_before)
	undo_redo.commit_action(false)
	_region.mask.emit_changed()


func _replace_surfaces(change: Callable) -> void:
	if _region == null or not _tool.begin(_region):
		return
	var before := _snapshot()
	change.call(_region.mask)
	var after := _snapshot()
	var undo_redo := get_undo_redo()
	undo_redo.create_action("Fill or clear soft region")
	undo_redo.add_do_method(self, "_set_surfaces", _region.mask, after)
	undo_redo.add_undo_method(self, "_set_surfaces", _region.mask, before)
	undo_redo.commit_action(false)
	if _overlay != null:
		_overlay.mesh = _tool.make_overlay()


func _set_surfaces(mask: SoftRegionMask, surfaces: Array) -> void:
	var typed: Array[PackedByteArray] = []
	for surface: PackedByteArray in surfaces:
		typed.append(surface.duplicate())
	mask.surfaces = typed
	mask.emit_changed()
	if _overlay != null and _tool.region != null:
		_overlay.mesh = _tool.make_overlay()
