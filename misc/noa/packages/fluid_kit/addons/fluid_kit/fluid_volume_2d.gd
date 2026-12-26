@tool
class_name FluidVolume2D
extends Node2D
## A rectangle of the 2D world in which a liquid is simulated and drawn: a glass to fill, a tank, a lava pit, a
## puzzle level. Add emitters (FluidEmitter2D) below it and FluidCollider2D nodes (walls, floors, bodies) to the scene.
## Units are pixels. The liquid is drawn as one smooth shape (metaballs) with a lit rim; it does not use 2D lights.
## Like the 3D volume it runs on the graphics card, or in script (a few hundred particles) with the Compatibility
## renderer. The rectangle does not rotate or scale: move it with its position only.

enum Backend { AUTO, GPU, CPU }
enum Quality { LOW, MEDIUM, HIGH, ULTRA }

const BLOB_SHADER := preload("res://addons/fluid_kit/shaders/fluid_blobs_2d.gdshader")
const SURFACE_SHADER := preload("res://addons/fluid_kit/shaders/fluid_surface_2d.gdshader")
const CPU_PARTICLE_LIMIT := 1500

@export var settings: FluidSettings:
	set(value):
		if settings != null and settings.changed.is_connected(_apply_look):
			settings.changed.disconnect(_apply_look)
		settings = value
		if settings != null:
			settings.changed.connect(_apply_look)
		_apply_look()
## Size of the rectangle in pixels. Its center is the position of this node.
@export var size := Vector2(800.0, 500.0):
	set(value):
		size = value.max(Vector2.ONE * 16.0)
		queue_redraw()
@export_range(100, 200000, 100, "or_greater") var max_particles := 4000
@export var backend: Backend = Backend.AUTO
@export var quality: Quality = Quality.MEDIUM
@export var gravity := Vector2(0.0, 980.0)
@export var open_bottom := false
@export var simulate := true

var solver: FluidSolver
var using_gpu := false
var status := ""

var _viewport: SubViewport
var _blobs: MultiMeshInstance2D
var _sprite: Sprite2D
var _blob_material: ShaderMaterial
var _surface_material: ShaderMaterial
var _cpu_texture: ImageTexture
var _cpu_image: Image
var _view_scale := 0.5
var _collider_map: Array = []
var _collider_list: Array = []
var _filled := false
var _shown := false


func _init() -> void:
	settings = FluidSettings.water()


func _ready() -> void:
	queue_redraw()
	if Engine.is_editor_hint():
		return
	rebuild()


func _exit_tree() -> void:
	if solver != null:
		solver.free_resources()
		solver = null


func _draw() -> void:
	if Engine.is_editor_hint():
		draw_rect(Rect2(-size * 0.5, size), Color(0.3, 0.7, 1.0, 0.8), false, 2.0)


func get_domain_rect() -> Rect2:
	return Rect2(global_position - size * 0.5, size)


func rebuild() -> void:
	if solver != null:
		solver.free_resources()
	for n in [_viewport, _sprite]:
		if n != null and is_instance_valid(n):
			n.queue_free()
	var want_gpu := backend == Backend.GPU or (backend == Backend.AUTO and FluidSolverGPU.is_supported())
	if want_gpu and not FluidSolverGPU.is_supported():
		push_warning("FluidVolume2D: no compute shaders here (Compatibility renderer or headless), using the CPU solver.")
		want_gpu = false
	var capacity := max_particles if want_gpu else mini(max_particles, CPU_PARTICLE_LIMIT)
	var rect := get_domain_rect()
	solver = FluidSolverGPU.new() if want_gpu else FluidSolverCPU.new()
	solver.substeps = [1, 2, 2, 3][quality]
	solver.iterations = [2, 3, 4, 5][quality]
	solver.kill_below = open_bottom
	solver.configure(settings, 2, Vector3(rect.position.x, rect.position.y, 0.0), Vector3(rect.end.x, rect.end.y, 0.0), capacity, Vector3(gravity.x, gravity.y, 0.0))
	using_gpu = want_gpu
	if want_gpu:
		var gpu := solver as FluidSolverGPU
		if not gpu.setup_gpu(1.0, false, true):
			status = gpu.error
			push_warning("FluidVolume2D: GPU solver failed (%s), using the CPU solver." % gpu.error)
			solver = null
			backend = Backend.CPU
			rebuild()
			return
	_build_render_nodes()
	_filled = false
	_shown = not using_gpu
	if _sprite != null:
		_sprite.visible = not using_gpu
	if _viewport != null:
		_viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS if not using_gpu else SubViewport.UPDATE_DISABLED
	status = "GPU" if want_gpu else "CPU"


func _build_render_nodes() -> void:
	var longest := maxf(size.x, size.y)
	var target: float = [512.0, 768.0, 1024.0, 1536.0][quality]
	_view_scale = minf(1.0, target / longest)
	_viewport = SubViewport.new()
	_viewport.name = "FluidViewport"
	_viewport.size = Vector2i((size * _view_scale).ceil())
	_viewport.transparent_bg = true
	_viewport.disable_3d = true
	_viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	_viewport.gui_disable_input = true
	add_child(_viewport, false, Node.INTERNAL_MODE_BACK)
	_blobs = MultiMeshInstance2D.new()
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_2D
	var quad := QuadMesh.new()
	quad.size = Vector2.ONE
	mm.mesh = quad
	mm.instance_count = solver.capacity
	var identity := PackedFloat32Array()
	identity.resize(solver.capacity * 8)
	for i in solver.capacity:
		identity[i * 8] = 1.0
		identity[i * 8 + 5] = 1.0
	mm.buffer = identity
	_blobs.multimesh = mm
	_blob_material = ShaderMaterial.new()
	_blob_material.shader = BLOB_SHADER
	if not using_gpu:
		_cpu_image = Image.create(256, maxi(1, ceili(solver.capacity / 256.0)), false, Image.FORMAT_RGBAF)
		_cpu_texture = ImageTexture.create_from_image(_cpu_image)
		_blob_material.set_shader_parameter("pos_tex", _cpu_texture)
	_blobs.material = _blob_material
	_viewport.add_child(_blobs)
	_sprite = Sprite2D.new()
	_sprite.name = "FluidSprite"
	_sprite.centered = false
	_sprite.position = -size * 0.5
	_sprite.scale = Vector2.ONE / _view_scale
	_sprite.texture = _viewport.get_texture()
	_surface_material = ShaderMaterial.new()
	_surface_material.shader = SURFACE_SHADER
	_sprite.material = _surface_material
	add_child(_sprite, false, Node.INTERNAL_MODE_BACK)
	_apply_look()


func _apply_look() -> void:
	if settings == null or _blob_material == null:
		return
	var rect := get_domain_rect()
	var spacing := settings.particle_spacing_2d
	_blob_material.set_shader_parameter("domain_min", rect.position)
	_blob_material.set_shader_parameter("view_scale", _view_scale)
	_blob_material.set_shader_parameter("radius", spacing * 2.0)
	_blob_material.set_shader_parameter("strength", 0.2)
	_surface_material.set_shader_parameter("color", settings.color)
	_surface_material.set_shader_parameter("deep_color", settings.deep_color)
	_surface_material.set_shader_parameter("opacity", settings.opacity)
	_surface_material.set_shader_parameter("foam", settings.foam)
	_surface_material.set_shader_parameter("glow", Vector3(settings.glow_color.r, settings.glow_color.g, settings.glow_color.b))
	_surface_material.set_shader_parameter("glow_energy", settings.glow_energy)


func spawn_particles(positions: PackedVector2Array, velocities := PackedVector2Array()) -> void:
	if solver == null:
		return
	var p3 := PackedVector3Array()
	var v3 := PackedVector3Array()
	for p in positions:
		p3.append(Vector3(p.x, p.y, 0.0))
	for v in velocities:
		v3.append(Vector3(v.x, v.y, 0.0))
	solver.spawn(p3, v3)


func fill_rect(rect: Rect2, velocity := Vector2.ZERO) -> void:
	var s := settings.particle_spacing_2d
	var pos := PackedVector2Array()
	var n := Vector2i((rect.size / s).floor())
	for y in n.y:
		for x in n.x:
			pos.append(rect.position + Vector2((x + 0.5) * s, (y + 0.5) * s))
	var vel := PackedVector2Array()
	vel.resize(pos.size())
	vel.fill(velocity)
	spawn_particles(pos, vel)


func _physics_process(delta: float) -> void:
	if Engine.is_editor_hint() or solver == null or not simulate:
		return
	if using_gpu and (solver as FluidSolverGPU).failed:
		# Creating the GPU resources failed (the error was printed once): continue with the script solver.
		push_warning("FluidVolume2D: the GPU solver could not be created (%s), switching to the CPU solver with fewer particles." % (solver as FluidSolverGPU).error)
		backend = Backend.CPU
		rebuild()
		return
	if using_gpu and not _shown:
		if not (solver as FluidSolverGPU).ready_on_gpu:
			return
		_shown = true
		_blob_material.set_shader_parameter("pos_tex", (solver as FluidSolverGPU).position_texture)
		_sprite.visible = true
		_viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	var emitters := find_children("*", "FluidEmitter2D", true, false)
	if not _filled:
		_filled = true
		for e in emitters:
			var em := e as FluidEmitter2D
			if em.shape != FluidEmitter2D.Shape.JET and em.fill_on_ready:
				solver.spawn(em.fill_points(settings.particle_spacing_2d), PackedVector3Array())
	_gather_colliders(delta)
	solver.set_colliders(_collider_list)
	for e in emitters:
		var made: Array = (e as FluidEmitter2D).produce(delta, settings.particle_spacing_2d)
		if (made[0] as PackedVector3Array).size() > 0:
			solver.spawn(made[0], made[1])
	solver.step(delta)
	_apply_forces(delta)
	if not using_gpu:
		_upload_cpu_positions()


func _gather_colliders(delta: float) -> void:
	_collider_list = []
	_collider_map = []
	var rect := get_domain_rect().grow(solver.spacing * 2.0)
	for node in get_tree().get_nodes_in_group(&"fluid_collider_2d"):
		var col := node as FluidCollider2D
		if col == null or not col.is_inside_tree() or not col.is_visible_in_tree():
			continue
		col.update_motion(delta)
		var first := _collider_list.size()
		for d in col.get_descriptions():
			if _collider_list.size() >= FluidSolver.MAX_COLLIDERS:
				break
			if _overlaps(d, rect):
				_collider_list.append(d)
		if _collider_list.size() > first:
			_collider_map.append([col, first, _collider_list.size() - first])


func _overlaps(d: Dictionary, rect: Rect2) -> bool:
	var type: int = d["type"]
	if type == FluidSolver.COLLIDER_PLANE or (int(d["flags"]) & FluidSolver.FLAG_INVERTED) != 0:
		return true
	var reach: float = d["radius"]
	var e: Vector3 = d["extents"]
	match type:
		FluidSolver.COLLIDER_BOX:
			reach = Vector2(e.x, e.y).length()
		FluidSolver.COLLIDER_CAPSULE:
			reach = e.x + reach
		FluidSolver.COLLIDER_CYLINDER:
			reach = sqrt(e.x * e.x + reach * reach)
	var c: Vector3 = d["center"]
	return rect.grow(reach).has_point(Vector2(c.x, c.y))


func _apply_forces(delta: float) -> void:
	var forces := solver.take_collider_forces(delta)
	for entry in _collider_map:
		var col: FluidCollider2D = entry[0]
		var first: int = entry[1]
		var count: int = entry[2]
		if forces.size() < (first + count) * 6:
			continue
		var com := col.body_center()
		var f := Vector2.ZERO
		var t := 0.0
		for k in range(first, first + count):
			var fk := Vector2(forces[k * 6], forces[k * 6 + 1])
			var center3: Vector3 = _collider_list[k]["center"]
			var arm := Vector2(center3.x, center3.y) - com
			f += fk
			t += forces[k * 6 + 5] + arm.cross(fk)
		col.apply_fluid_force(f, t)


func _upload_cpu_positions() -> void:
	var cpu := solver as FluidSolverCPU
	var data := PackedFloat32Array()
	data.resize(_cpu_image.get_width() * _cpu_image.get_height() * 4)
	for i in cpu.high_water:
		var p := cpu.pos[i]
		data[i * 4] = p.x
		data[i * 4 + 1] = p.y
		data[i * 4 + 2] = 0.0
		data[i * 4 + 3] = float(cpu.alive[i])
	_cpu_image.set_data(_cpu_image.get_width(), _cpu_image.get_height(), false, Image.FORMAT_RGBAF, data.to_byte_array())
	_cpu_texture.update(_cpu_image)
