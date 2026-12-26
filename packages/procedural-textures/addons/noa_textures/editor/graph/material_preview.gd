@tool
class_name TextureGraphMaterialPreview
extends VBoxContainer
## The finished material of a texture graph on a sphere, a cube or a tiled plane.
##
## The textures are made by the generator's background queue (TextureGraphs.request), so the editor
## keeps working while they render. Changes are collected: while one picture renders, newer changes
## wait, and only the newest state is rendered next. Drag with the left mouse button to turn the
## shape, mouse wheel to zoom.

signal status_changed(text : String)

enum Shape { SPHERE, CUBE, PLANE }

const SIZES : Array[int] = [128, 256, 512, 1024]
const DEBOUNCE : float = 0.8

var _viewport : SubViewport
var _container : SubViewportContainer
var _pivot : Node3D
var _camera : Camera3D
var _mesh_instance : MeshInstance3D
var _material : StandardMaterial3D = StandardMaterial3D.new()
var _shape_option : OptionButton
var _size_option : OptionButton
var _tiling : SpinBox
var _label : Label
var _timer : Timer

var _wanted : String = ""        # the newest recipe text that has not been rendered yet
var _has_wanted : bool = false
var _busy : bool = false
var _distance : float = 2.4
var _size : int = 256
var rendered_count : int = 0     # for tests
var last_result : TextureGraphResult = null


func _ready() -> void:
	name = "TextureGraphMaterialPreview"
	_build_controls()
	_build_scene()
	_apply_shape()
	_timer = Timer.new()
	_timer.one_shot = true
	_timer.wait_time = DEBOUNCE
	_timer.timeout.connect(_start_render)
	add_child(_timer)

func TTR(text : String) -> String:
	return text

func _build_controls() -> void:
	var bar : HBoxContainer = HBoxContainer.new()
	add_child(bar)
	_shape_option = OptionButton.new()
	_shape_option.add_item(TTR("Sphere"), Shape.SPHERE)
	_shape_option.add_item(TTR("Cube"), Shape.CUBE)
	_shape_option.add_item(TTR("Tiled plane"), Shape.PLANE)
	_shape_option.item_selected.connect(func(_i): _apply_shape())
	bar.add_child(_shape_option)
	_size_option = OptionButton.new()
	for s in SIZES:
		_size_option.add_item("%d px" % s, s)
	_size_option.select(1)
	_size_option.tooltip_text = TTR("Size of the textures made for this preview")
	_size_option.item_selected.connect(func(i):
		_size = _size_option.get_item_id(i)
		request_update(_wanted_or_last()))
	bar.add_child(_size_option)
	_tiling = SpinBox.new()
	_tiling.min_value = 1
	_tiling.max_value = 16
	_tiling.step = 1
	_tiling.value = 3
	_tiling.prefix = TTR("Tiles")
	_tiling.tooltip_text = TTR("How often the texture repeats on the plane")
	_tiling.value_changed.connect(func(_v): _apply_shape())
	bar.add_child(_tiling)
	_label = Label.new()
	_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_label.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	bar.add_child(_label)

	_container = SubViewportContainer.new()
	_container.stretch = true
	_container.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_container.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_container.custom_minimum_size = Vector2(160, 160)
	_container.gui_input.connect(_on_view_input)
	add_child(_container)

func _build_scene() -> void:
	_viewport = SubViewport.new()
	_viewport.own_world_3d = true
	_viewport.msaa_3d = Viewport.MSAA_4X
	_viewport.handle_input_locally = false
	_viewport.size = Vector2i(320, 320)
	_viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	_container.add_child(_viewport)

	var environment : Environment = Environment.new()
	environment.background_mode = Environment.BG_COLOR
	environment.background_color = Color(0.13, 0.14, 0.16)
	var sky : Sky = Sky.new()
	var sky_material : ProceduralSkyMaterial = ProceduralSkyMaterial.new()
	sky_material.sky_top_color = Color(0.45, 0.6, 0.85)
	sky_material.sky_horizon_color = Color(0.8, 0.82, 0.85)
	sky_material.ground_bottom_color = Color(0.25, 0.23, 0.2)
	sky_material.ground_horizon_color = Color(0.6, 0.58, 0.55)
	sky.sky_material = sky_material
	environment.sky = sky
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	environment.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	environment.ambient_light_energy = 0.7
	var world_environment : WorldEnvironment = WorldEnvironment.new()
	world_environment.environment = environment
	_viewport.add_child(world_environment)

	var light : DirectionalLight3D = DirectionalLight3D.new()
	light.rotation_degrees = Vector3(-45, -35, 0)
	light.light_energy = 1.6
	_viewport.add_child(light)

	_pivot = Node3D.new()
	_viewport.add_child(_pivot)
	_mesh_instance = MeshInstance3D.new()
	_mesh_instance.material_override = _material
	_pivot.add_child(_mesh_instance)

	_camera = Camera3D.new()
	_camera.fov = 40.0
	_viewport.add_child(_camera)
	_update_camera()
	_material.albedo_color = Color(0.7, 0.7, 0.7)
	_material.roughness = 0.6

func _update_camera() -> void:
	_camera.position = Vector3(0, 0, _distance)
	_camera.look_at(Vector3.ZERO, Vector3.UP)

func _apply_shape() -> void:
	var shape : int = _shape_option.get_selected_id()
	match shape:
		Shape.CUBE:
			var cube : BoxMesh = BoxMesh.new()
			cube.size = Vector3(1.2, 1.2, 1.2)
			_mesh_instance.mesh = cube
			_pivot.rotation_degrees = Vector3(-22, 35, 0)
			_material.uv1_scale = Vector3.ONE
		Shape.PLANE:
			var plane : PlaneMesh = PlaneMesh.new()
			plane.size = Vector2(2.0, 2.0)
			plane.orientation = PlaneMesh.FACE_Z
			_mesh_instance.mesh = plane
			_pivot.rotation_degrees = Vector3(-15, 20, 0)
			var tiles : float = _tiling.value
			_material.uv1_scale = Vector3(tiles, tiles, 1.0)
		_:
			var sphere : SphereMesh = SphereMesh.new()
			sphere.radius = 0.8
			sphere.height = 1.6
			sphere.radial_segments = 96
			sphere.rings = 48
			_mesh_instance.mesh = sphere
			_pivot.rotation_degrees = Vector3(-10, 0, 0)
			_material.uv1_scale = Vector3.ONE
	_tiling.visible = shape == Shape.PLANE
	_material.texture_repeat = true

func _on_view_input(event : InputEvent) -> void:
	if event is InputEventMouseMotion and (event.button_mask & MOUSE_BUTTON_MASK_LEFT) != 0:
		_pivot.rotate_y(event.relative.x * 0.01)
		_pivot.rotate_x(event.relative.y * 0.01)
	elif event is InputEventMouseButton and event.pressed:
		if event.button_index == MOUSE_BUTTON_WHEEL_UP:
			_distance = maxf(_distance / 1.1, 1.2)
			_update_camera()
		elif event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			_distance = minf(_distance * 1.1, 6.0)
			_update_camera()

func _wanted_or_last() -> String:
	return _wanted

func _set_label(text : String) -> void:
	if _label != null:
		_label.text = text
	status_changed.emit(text)

## Asks for a new picture of [param recipe_text] (the whole graph as text). The newest request wins.
func request_update(recipe_text : String) -> void:
	if recipe_text.is_empty():
		return
	_wanted = recipe_text
	_has_wanted = true
	if _timer != null and is_inside_tree():
		_timer.start()
		_set_label(TTR("Changed ..."))

## Starts at once (tests, and the first picture after opening a file).
func update_now(recipe_text : String) -> void:
	_wanted = recipe_text
	_has_wanted = true
	await _start_render()

func _start_render() -> void:
	if _busy or not _has_wanted:
		return
	_busy = true
	while _has_wanted:
		var text : String = _wanted
		_has_wanted = false
		_set_label(TTR("Rendering %d px ...") % _size)
		var graph : TextureGraph = TextureGraph.new()
		graph.recipe_text = text
		graph.use_cache = false
		graph.generate_mipmaps = true
		var started : int = Time.get_ticks_msec()
		var request : TextureGraphs.Request = TextureGraphs.request(graph, -10, _size)
		var result : TextureGraphResult = await request.wait()
		if not is_inside_tree():
			break
		if result == null or result.textures.is_empty():
			if not _has_wanted:
				_set_label(TTR("No material to show (the graph needs a Material node with inputs)."))
			continue
		if _has_wanted:
			continue   # an even newer state is waiting: do not show this one
		last_result = result
		rendered_count += 1
		_material = StandardMaterial3D.new()
		result.apply_to(_material)
		_material.texture_repeat = true
		_mesh_instance.material_override = _material
		_apply_shape()
		_set_label(TTR("%d px, %.1f s") % [_size, (Time.get_ticks_msec() - started) / 1000.0])
	_busy = false

func is_rendering() -> bool:
	return _busy or _has_wanted

func get_preview_material() -> StandardMaterial3D:
	return _material
