@tool
class_name FluidVolume3D
extends Node3D
## A box of space in which a liquid is simulated and drawn. Add emitters (FluidEmitter3D) below it and put
## FluidCollider3D nodes (glass, floor, boats) into the scene. The liquid lives only inside the box; what leaves
## it through the open bottom (open_bottom) is removed.
##
## The simulation runs on the graphics card (Forward+ and Mobile renderer) or, with the Compatibility renderer
## and on servers, in script with a few hundred particles. The box does not rotate or scale: move it with its
## position only.

enum Backend { AUTO, GPU, CPU }
enum Quality { LOW, MEDIUM, HIGH, ULTRA }
enum Look { SURFACE, PARTICLES }

const SURFACE_SHADER := preload("res://addons/fluid_kit/shaders/fluid_surface.gdshader")
const PARTICLE_SHADER := preload("res://addons/fluid_kit/shaders/fluid_particles_3d.gdshader")
const CPU_PARTICLE_LIMIT := 1200

@export var settings: FluidSettings:
	set(value):
		if settings != null and settings.changed.is_connected(_apply_look):
			settings.changed.disconnect(_apply_look)
		settings = value
		if settings != null:
			settings.changed.connect(_apply_look)
		_apply_look()
## Size of the box in meters. Its center is the position of this node.
@export var size := Vector3(2.0, 2.0, 2.0):
	set(value):
		size = value.max(Vector3.ONE * 0.05)
		_update_outline()
## Most particles alive at once. When it is reached the oldest are replaced. 1 m³ of water takes
## (1 / spacing)³ particles: 125000 for the default 2 cm.
@export_range(100, 1000000, 100, "or_greater") var max_particles := 20000
@export var backend: Backend = Backend.AUTO
@export var quality: Quality = Quality.MEDIUM:
	set(value):
		quality = value
		_apply_look()
## SURFACE needs the GPU; PARTICLES draws every particle as a small sphere (and is the look on the CPU).
@export var look: Look = Look.SURFACE
@export var gravity := Vector3(0.0, -9.81, 0.0)
## Liquid that falls out of the bottom of the box disappears (a waterfall, a drain in the floor).
@export var open_bottom := false
@export var simulate := true

var solver: FluidSolver
var using_gpu := false
var status := ""

var _surface: MeshInstance3D
var _particles: MultiMeshInstance3D
var _outline: MeshInstance3D
var _material_surface: ShaderMaterial
var _material_particles: ShaderMaterial
var _cpu_texture: ImageTexture
var _cpu_image: Image
var _collider_map: Array = []
var _collider_list: Array = []
var _emitters: Array = []
var _filled := false
var _shown := false


func _init() -> void:
	settings = FluidSettings.water()


func _ready() -> void:
	_update_outline()
	if Engine.is_editor_hint():
		return
	rebuild()


func _exit_tree() -> void:
	if solver != null:
		solver.free_resources()
		solver = null


func get_domain_aabb() -> AABB:
	return AABB(global_position - size * 0.5, size)


func get_particle_spacing() -> float:
	return settings.particle_spacing


## Creates the solver and the drawing again (after changing the size, the budget or the liquid).
func rebuild() -> void:
	if solver != null:
		solver.free_resources()
	_clear_render_nodes()
	var want_gpu := backend == Backend.GPU or (backend == Backend.AUTO and FluidSolverGPU.is_supported())
	if want_gpu and not FluidSolverGPU.is_supported():
		push_warning("FluidVolume3D: no compute shaders here (Compatibility renderer or headless), using the CPU solver.")
		want_gpu = false
	var capacity := max_particles if want_gpu else mini(max_particles, CPU_PARTICLE_LIMIT)
	var domain := get_domain_aabb()
	if want_gpu:
		solver = FluidSolverGPU.new()
	else:
		solver = FluidSolverCPU.new()
	solver.substeps = [1, 2, 2, 3][quality]
	solver.iterations = [2, 3, 4, 5][quality]
	solver.kill_below = open_bottom
	solver.configure(settings, 3, domain.position, domain.end, capacity, gravity)
	using_gpu = want_gpu
	if want_gpu:
		var gpu := solver as FluidSolverGPU
		var factor: float = [1.25, 1.0, 0.8, 0.6][quality]
		if not gpu.setup_gpu(factor, look == Look.SURFACE, true):
			status = gpu.error
			push_warning("FluidVolume3D: GPU solver failed (%s), using the CPU solver." % gpu.error)
			solver = null
			backend = Backend.CPU
			rebuild()
			return
	_build_render_nodes()
	_filled = false
	_shown = not using_gpu
	_set_render_visible(not using_gpu)
	status = "GPU" if want_gpu else "CPU"


## The drawing waits until the GPU resources exist (a failed creation must not leave a node sampling an empty texture).
func _set_render_visible(on: bool) -> void:
	for n in [_surface, _particles]:
		if n != null and is_instance_valid(n):
			n.visible = on


func _clear_render_nodes() -> void:
	for n in [_surface, _particles]:
		if n != null and is_instance_valid(n):
			n.queue_free()
	_surface = null
	_particles = null


func _build_render_nodes() -> void:
	var domain := get_domain_aabb()
	if using_gpu and look == Look.SURFACE:
		_surface = MeshInstance3D.new()
		_surface.name = "FluidSurface"
		var box := BoxMesh.new()
		box.size = size
		_surface.mesh = box
		_surface.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		_material_surface = ShaderMaterial.new()
		_material_surface.shader = SURFACE_SHADER
		_surface.material_override = _material_surface
		add_child(_surface, false, Node.INTERNAL_MODE_BACK)
	else:
		_particles = MultiMeshInstance3D.new()
		_particles.name = "FluidParticles"
		var mm := MultiMesh.new()
		mm.transform_format = MultiMesh.TRANSFORM_3D
		var quad := QuadMesh.new()
		quad.size = Vector2.ONE
		mm.mesh = quad
		mm.instance_count = solver.capacity
		var identity := PackedFloat32Array()
		identity.resize(solver.capacity * 12)
		for i in solver.capacity:
			identity[i * 12] = 1.0
			identity[i * 12 + 5] = 1.0
			identity[i * 12 + 10] = 1.0
		mm.buffer = identity
		_particles.multimesh = mm
		_particles.custom_aabb = AABB(-size * 0.5, size)
		_particles.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		_material_particles = ShaderMaterial.new()
		_material_particles.shader = PARTICLE_SHADER
		if not using_gpu:
			_cpu_image = Image.create(256, maxi(1, ceili(solver.capacity / 256.0)), false, Image.FORMAT_RGBAF)
			_cpu_texture = ImageTexture.create_from_image(_cpu_image)
			_material_particles.set_shader_parameter("pos_tex", _cpu_texture)
		_particles.material_override = _material_particles
		add_child(_particles, false, Node.INTERNAL_MODE_BACK)
	_apply_look()


func _apply_look() -> void:
	if settings == null or not is_inside_tree() or (_material_surface == null and _material_particles == null):
		return
	var domain := get_domain_aabb()
	var voxel := 0.02
	if solver is FluidSolverGPU:
		voxel = (solver as FluidSolverGPU).voxel
	var m := _material_surface
	if m != null:
		m.set_shader_parameter("domain_min", domain.position)
		m.set_shader_parameter("domain_size", size)
		m.set_shader_parameter("voxel", voxel)
		m.set_shader_parameter("max_steps", [48, 72, 110, 160][quality])
		m.set_shader_parameter("color", settings.color)
		m.set_shader_parameter("deep_color", settings.deep_color)
		m.set_shader_parameter("absorption", settings.absorption)
		m.set_shader_parameter("refraction", settings.refraction)
		m.set_shader_parameter("roughness", settings.roughness)
		m.set_shader_parameter("foam", settings.foam)
		m.set_shader_parameter("opacity", settings.opacity)
		m.set_shader_parameter("glow", settings.glow_color * settings.glow_energy)
	var p := _material_particles
	if p != null:
		p.set_shader_parameter("radius", settings.particle_spacing * 0.6)
		p.set_shader_parameter("color", settings.color)
		p.set_shader_parameter("opacity", settings.opacity)
		p.set_shader_parameter("glow", settings.glow_color * settings.glow_energy)


func _update_outline() -> void:
	if not Engine.is_editor_hint() or not is_inside_tree():
		return
	if _outline == null:
		_outline = MeshInstance3D.new()
		_outline.name = "Outline"
		var mat := StandardMaterial3D.new()
		mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		mat.albedo_color = Color(0.3, 0.7, 1.0)
		_outline.material_override = mat
		add_child(_outline, false, Node.INTERNAL_MODE_BACK)
	var im := ImmediateMesh.new()
	var h := size * 0.5
	var c := [Vector3(-h.x, -h.y, -h.z), Vector3(h.x, -h.y, -h.z), Vector3(h.x, -h.y, h.z), Vector3(-h.x, -h.y, h.z),
		Vector3(-h.x, h.y, -h.z), Vector3(h.x, h.y, -h.z), Vector3(h.x, h.y, h.z), Vector3(-h.x, h.y, h.z)]
	im.surface_begin(Mesh.PRIMITIVE_LINES)
	for e in [[0, 1], [1, 2], [2, 3], [3, 0], [4, 5], [5, 6], [6, 7], [7, 4], [0, 4], [1, 5], [2, 6], [3, 7]]:
		im.surface_add_vertex(c[e[0]])
		im.surface_add_vertex(c[e[1]])
	im.surface_end()
	_outline.mesh = im


## Adds particles by hand. Velocities may be shorter than the positions (the rest start at rest).
func spawn_particles(positions: PackedVector3Array, velocities := PackedVector3Array()) -> void:
	if solver != null:
		solver.spawn(positions, velocities)


## Fills a box (world space) with liquid at rest density.
func fill_box(box: AABB, velocity := Vector3.ZERO) -> void:
	var s := settings.particle_spacing
	var pos := PackedVector3Array()
	var n := Vector3i((box.size / s).floor())
	for z in n.z:
		for y in n.y:
			for x in n.x:
				pos.append(box.position + Vector3((x + 0.5) * s, (y + 0.5) * s, (z + 0.5) * s))
	var vel := PackedVector3Array()
	vel.resize(pos.size())
	vel.fill(velocity)
	spawn_particles(pos, vel)


func _physics_process(delta: float) -> void:
	if Engine.is_editor_hint() or solver == null or not simulate:
		return
	if using_gpu and (solver as FluidSolverGPU).failed:
		# Creating the GPU resources failed (the error was printed once): continue with the script solver.
		push_warning("FluidVolume3D: the GPU solver could not be created (%s), switching to the CPU solver with fewer particles." % (solver as FluidSolverGPU).error)
		backend = Backend.CPU
		rebuild()
		return
	if using_gpu and not _shown:
		if not (solver as FluidSolverGPU).ready_on_gpu:
			return
		_shown = true
		var gpu := solver as FluidSolverGPU
		if _material_surface != null:
			_material_surface.set_shader_parameter("field", gpu.field_texture)
		if _material_particles != null:
			_material_particles.set_shader_parameter("pos_tex", gpu.position_texture)
		_set_render_visible(true)
	if not _filled:
		_filled = true
		for e in find_children("*", "FluidEmitter3D", true, false):
			var em := e as FluidEmitter3D
			if em.shape != FluidEmitter3D.Shape.JET and em.fill_on_ready:
				spawn_particles(em.fill_points(settings.particle_spacing))
	_gather_colliders(delta)
	solver.set_colliders(_collider_list)
	for e in find_children("*", "FluidEmitter3D", true, false):
		var made: Array = (e as FluidEmitter3D).produce(delta, settings.particle_spacing)
		if (made[0] as PackedVector3Array).size() > 0:
			spawn_particles(made[0], made[1])
	solver.step(delta)
	_apply_forces(delta)
	if not using_gpu and _particles != null:
		_upload_cpu_positions()


func _gather_colliders(delta: float) -> void:
	_collider_list = []
	_collider_map = []
	var domain := get_domain_aabb().grow(solver.spacing * 2.0)
	for node in get_tree().get_nodes_in_group(&"fluid_collider_3d"):
		var col := node as FluidCollider3D
		if col == null or not col.is_inside_tree() or not col.is_visible_in_tree():
			continue
		col.update_motion(delta)
		var first := _collider_list.size()
		for d in col.get_descriptions():
			if _collider_list.size() >= FluidSolver.MAX_COLLIDERS:
				break
			if _overlaps(d, domain):
				_collider_list.append(d)
		if _collider_list.size() > first:
			_collider_map.append([col, first, _collider_list.size() - first])


func _overlaps(d: Dictionary, domain: AABB) -> bool:
	var type: int = d["type"]
	if type == FluidSolver.COLLIDER_PLANE or (int(d["flags"]) & FluidSolver.FLAG_INVERTED) != 0:
		return true
	var reach: float = d["radius"]
	var e: Vector3 = d["extents"]
	match type:
		FluidSolver.COLLIDER_BOX:
			reach = e.length()
		FluidSolver.COLLIDER_CAPSULE:
			reach = e.x + reach
		FluidSolver.COLLIDER_CYLINDER:
			reach = sqrt(e.x * e.x + reach * reach)
	return domain.grow(reach).has_point(d["center"])


func _apply_forces(delta: float) -> void:
	var forces := solver.take_collider_forces(delta)
	for entry in _collider_map:
		var col: FluidCollider3D = entry[0]
		var first: int = entry[1]
		var count: int = entry[2]
		if forces.size() < (first + count) * 6:
			continue
		var com := col.body_center()
		var f := Vector3.ZERO
		var t := Vector3.ZERO
		for k in range(first, first + count):
			var fk := Vector3(forces[k * 6], forces[k * 6 + 1], forces[k * 6 + 2])
			var tk := Vector3(forces[k * 6 + 3], forces[k * 6 + 4], forces[k * 6 + 5])
			f += fk
			var center: Vector3 = _collider_list[k]["center"]
			t += tk + (center - com).cross(fk)
		col.apply_fluid_force(f, t)


func _upload_cpu_positions() -> void:
	var cpu := solver as FluidSolverCPU
	var n := cpu.high_water
	var data := PackedFloat32Array()
	data.resize(_cpu_image.get_width() * _cpu_image.get_height() * 4)
	for i in n:
		var p := cpu.pos[i]
		data[i * 4] = p.x
		data[i * 4 + 1] = p.y
		data[i * 4 + 2] = p.z
		data[i * 4 + 3] = float(cpu.alive[i])
	_cpu_image.set_data(_cpu_image.get_width(), _cpu_image.get_height(), false, Image.FORMAT_RGBAF, data.to_byte_array())
	_cpu_texture.update(_cpu_image)
