class_name CaptureRig
extends Node
## A viewport that renders the running scene at any size, independent of the window. It shares the world of the
## game viewport and copies the camera each frame just before drawing, so the picture matches the game exactly.
## For a single node, everything else is hidden and the background is transparent.

const ISOLATE_BIT := 1 << 19

var viewport: SubViewport
var camera: Camera3D

var _settings: RecorderSettings
var _source_camera_path: NodePath
var _isolated: Node
var _saved_layers := {}
var _saved_light_masks := {}
var _saved_2d_layers := {}
var _transparent_env: Environment
var _env_source: Environment


func setup(settings: RecorderSettings, window_size: Vector2i) -> void:
	_settings = settings
	var main := get_viewport()
	viewport = SubViewport.new()
	viewport.name = "CaptureViewport"
	var size := settings.size if settings.size.x > 0 and settings.size.y > 0 else window_size
	viewport.size = size
	viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	viewport.world_3d = main.world_3d
	viewport.world_2d = main.world_2d
	viewport.msaa_3d = settings.msaa as Viewport.MSAA
	viewport.msaa_2d = settings.msaa as Viewport.MSAA
	viewport.screen_space_aa = main.screen_space_aa
	viewport.use_taa = main.use_taa
	viewport.use_debanding = main.use_debanding
	viewport.positional_shadow_atlas_size = main.positional_shadow_atlas_size
	viewport.canvas_item_default_texture_filter = main.canvas_item_default_texture_filter
	add_child(viewport)

	camera = Camera3D.new()
	camera.name = "CaptureCamera"
	viewport.add_child(camera)
	camera.current = true

	if settings.source == RecorderSettings.Source.CAMERA:
		_source_camera_path = settings.camera_path
	elif settings.source == RecorderSettings.Source.NODE:
		viewport.transparent_bg = true
		_isolate(get_tree().root.get_node_or_null(settings.node_path) if settings.node_path.is_absolute() else _find_node(settings.node_path))
	RenderingServer.frame_pre_draw.connect(_sync)


func _exit_tree() -> void:
	if RenderingServer.frame_pre_draw.is_connected(_sync):
		RenderingServer.frame_pre_draw.disconnect(_sync)
	_restore()


func get_rid() -> RID:
	return viewport.get_viewport_rid()


func _find_node(path: NodePath) -> Node:
	var scene := get_tree().current_scene
	if scene and scene.has_node(path):
		return scene.get_node(path)
	return get_tree().root.get_node_or_null(path)


func _source_camera() -> Camera3D:
	if not _source_camera_path.is_empty():
		var n := _find_node(_source_camera_path)
		if n is Camera3D:
			return n
	# The camera the game is looking through (not our own).
	var cam := get_tree().root.get_camera_3d()
	return cam


func _sync() -> void:
	var main := get_tree().root
	var src := _source_camera()
	if src and is_instance_valid(src):
		camera.global_transform = src.global_transform
		camera.projection = src.projection
		camera.fov = src.fov
		camera.size = src.size
		camera.frustum_offset = src.frustum_offset
		camera.near = src.near
		camera.far = src.far
		camera.keep_aspect = src.keep_aspect
		camera.h_offset = src.h_offset
		camera.v_offset = src.v_offset
		camera.attributes = src.attributes
		camera.compositor = src.compositor
		if _isolated:
			camera.cull_mask = ISOLATE_BIT
			camera.environment = _environment_without_background(src.environment if src.environment else main.world_3d.environment)
		else:
			camera.cull_mask = src.cull_mask
			camera.environment = src.environment
	# 2D: same view of the canvas, scaled to the capture size.
	var vp_size := Vector2(main.get_visible_rect().size)
	if vp_size.x > 0 and vp_size.y > 0:
		var s := Vector2(viewport.size) / vp_size
		viewport.canvas_transform = Transform2D().scaled(s) * main.canvas_transform
		viewport.global_canvas_transform = Transform2D().scaled(s) * main.global_canvas_transform


func _environment_without_background(env: Environment) -> Environment:
	if env == null:
		return null
	if env == _env_source and _transparent_env:
		return _transparent_env
	_env_source = env
	_transparent_env = env.duplicate()
	if env.background_mode == Environment.BG_SKY:
		# The sky still lights the node, it is just not drawn.
		_transparent_env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
		_transparent_env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	_transparent_env.background_mode = Environment.BG_CLEAR_COLOR
	return _transparent_env


func _isolate(node: Node) -> void:
	if node == null:
		push_error("CaptureRig: the node to record was not found: %s" % _settings.node_path)
		return
	_isolated = node
	var light_nodes := _all_nodes(get_tree().root)
	for n in _all_nodes(node):
		if n is VisualInstance3D:
			_saved_layers[n] = n.layers
			n.layers = ISOLATE_BIT
		elif n is CanvasItem:
			_saved_2d_layers[n] = n.visibility_layer
			n.visibility_layer = ISOLATE_BIT
	# Lights are visual instances, too: the camera only sees (and uses) lights that share a layer with it.
	for l in light_nodes:
		if l is Light3D and not _saved_layers.has(l):
			_saved_light_masks[l] = [l.light_cull_mask, l.layers]
			l.light_cull_mask |= ISOLATE_BIT
			l.layers |= ISOLATE_BIT
	viewport.canvas_cull_mask = ISOLATE_BIT


func _restore() -> void:
	for n in _saved_layers:
		if is_instance_valid(n):
			n.layers = _saved_layers[n]
	for n in _saved_2d_layers:
		if is_instance_valid(n):
			n.visibility_layer = _saved_2d_layers[n]
	for l in _saved_light_masks:
		if is_instance_valid(l):
			l.light_cull_mask = _saved_light_masks[l][0]
			l.layers = _saved_light_masks[l][1]
	_saved_layers.clear()
	_saved_2d_layers.clear()
	_saved_light_masks.clear()
	_isolated = null


func _all_nodes(root: Node) -> Array[Node]:
	var out: Array[Node] = [root]
	var i := 0
	while i < out.size():
		out.append_array(out[i].get_children())
		i += 1
	return out
