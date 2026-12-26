class_name FluidSolverGPU
extends FluidSolver
## The simulation on the graphics card (compute shaders, Forward+ and Mobile renderer, Vulkan/Direct3D 12/Metal).
## All work is queued on the render thread and runs before the frame is drawn. Nothing is read back
## except the small block with the forces on the colliders (asynchronously, one or two frames late).

const SHADER_DIR := "res://addons/fluid_kit/shaders/"
const POS_TEXTURE_WIDTH := 256
const PARAM_BYTES := 256

const B_PARAMS := 0
const B_POS := 1
const B_VEL := 2
const B_PRED := 3
const B_DPOS := 4
const B_LAMBDA := 5
const B_VTMP := 6
const B_COUNTS := 7
const B_ITEMS := 8
const B_COLLIDERS := 9
const B_FORCES := 10
const B_FIELD := 11
const B_POSIMG := 12

## Kernel name -> bindings of its uniform set (binding 0, the parameters, is always there).
const KERNELS := {
	"clear_grid": [B_COUNTS],
	"clear_forces": [B_FORCES],
	"predict": [B_POS, B_VEL, B_PRED],
	"build_grid": [B_PRED, B_COUNTS, B_ITEMS],
	"lambda": [B_PRED, B_LAMBDA, B_COUNTS, B_ITEMS],
	"delta": [B_PRED, B_DPOS, B_LAMBDA, B_COUNTS, B_ITEMS],
	"apply_delta": [B_POS, B_PRED, B_DPOS, B_COLLIDERS, B_FORCES],
	"finalize": [B_POS, B_PRED, B_VTMP],
	"viscosity": [B_POS, B_VEL, B_VTMP, B_COUNTS, B_ITEMS],
	"density_field": [B_POS, B_VEL, B_COUNTS, B_ITEMS, B_FIELD],
	"export_positions": [B_POS, B_VEL, B_POSIMG],
}

var rd: RenderingDevice
var error := ""
var ready_on_gpu := false
## Set when creating the buffers, textures or shaders failed (a full graphics card, a driver error). The solver then does nothing;
## FluidVolume3D/2D switch to the CPU solver when they see it.
var failed := false
var _freed := false
## Surface field for the 3D drawing (sample it with a sampler3D; red = density, green = speed).
var field_texture: Texture3DRD
## Particle positions as a texture, 256 per row (xyz, w = alive).
var position_texture: Texture2DRD
var want_field := true
var want_positions := true
var voxel := 0.02
var field_dim := Vector3i.ONE
var field_radius := 0.04
var field_norm := 1.0
var high_water := 0

var _buffers := {}
var _kernels := {}
var _alt_build_set := RID()
var _field_rid := RID()
var _posimg_rid := RID()
var _pending: Array = []
var _impulse_acc := PackedFloat32Array()
## Number of force read-backs that arrived (diagnostics).
var force_callbacks := 0


static func is_supported() -> bool:
	var server := RenderingServer.get_rendering_device()
	return server != null


## Prepares the buffers and shaders. voxel_factor is the size of one voxel of the surface field in particle spacings.
func setup_gpu(voxel_factor: float, with_field: bool, with_positions: bool) -> bool:
	rd = RenderingServer.get_rendering_device()
	if rd == null:
		error = "no RenderingDevice (Compatibility renderer or headless)"
		return false
	want_field = with_field and dim == 3
	want_positions = with_positions
	voxel = spacing * voxel_factor
	field_radius = h * 0.95
	field_norm = 1.0 / FluidMath.field_sum(spacing, field_radius, dim)
	var size := bmax - bmin
	field_dim = Vector3i(maxi(1, ceili(size.x / voxel)), maxi(1, ceili(size.y / voxel)), maxi(1, ceili(size.z / voxel)))
	while want_field and field_dim.x * field_dim.y * field_dim.z > 16000000:
		voxel *= 1.25
		field_dim = Vector3i(maxi(1, ceili(size.x / voxel)), maxi(1, ceili(size.y / voxel)), maxi(1, ceili(size.z / voxel)))
	if not want_field:
		field_dim = Vector3i.ONE
	field_texture = Texture3DRD.new()
	position_texture = Texture2DRD.new()
	RenderingServer.call_on_render_thread(_create_resources)
	return true


func _create_resources() -> void:
	if not _create_resources_inner():
		failed = true
		ready_on_gpu = false
		if error == "":
			error = "could not create the GPU resources (out of video memory?)"
		push_error("Fluid Kit: %s. %d particles need about %d MB of video memory." % [error, capacity, _estimated_bytes() / 1048576])
		_free_gpu()


func _estimated_bytes() -> int:
	return capacity * 84 + cell_count() * (4 + cell_cap * 4) + field_dim.x * field_dim.y * field_dim.z * 4


func _create_resources_inner() -> bool:
	var cells := cell_count()
	if not _new_buffer("params", PARAM_BYTES):
		return false
	if not _new_buffer("pos", capacity * 16):
		return false
	if not _new_buffer("vel", capacity * 16):
		return false
	if not _new_buffer("pred", capacity * 16):
		return false
	if not _new_buffer("dpos", capacity * 16):
		return false
	if not _new_buffer("lambda", capacity * 4):
		return false
	if not _new_buffer("vtmp", capacity * 16):
		return false
	if not _new_buffer("counts", cells * 4):
		return false
	if not _new_buffer("items", cells * cell_cap * 4):
		return false
	if not _new_buffer("colliders", MAX_COLLIDERS * 8 * 16):
		return false
	if not _new_buffer("forces", MAX_COLLIDERS * 8 * 4):
		return false
	var fmt := RDTextureFormat.new()
	fmt.texture_type = RenderingDevice.TEXTURE_TYPE_3D
	fmt.format = RenderingDevice.DATA_FORMAT_R16G16_SFLOAT
	fmt.width = field_dim.x
	fmt.height = field_dim.y
	fmt.depth = field_dim.z
	fmt.usage_bits = RenderingDevice.TEXTURE_USAGE_STORAGE_BIT | RenderingDevice.TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice.TEXTURE_USAGE_CAN_UPDATE_BIT | RenderingDevice.TEXTURE_USAGE_CAN_COPY_FROM_BIT | RenderingDevice.TEXTURE_USAGE_CAN_COPY_TO_BIT
	_field_rid = rd.texture_create(fmt, RDTextureView.new(), [])
	if not _field_rid.is_valid():
		return false
	rd.texture_clear(_field_rid, Color(0, 0, 0, 0), 0, 1, 0, 1)
	var pf := RDTextureFormat.new()
	pf.texture_type = RenderingDevice.TEXTURE_TYPE_2D
	pf.format = RenderingDevice.DATA_FORMAT_R32G32B32A32_SFLOAT
	pf.width = POS_TEXTURE_WIDTH
	pf.height = maxi(1, ceili(capacity / float(POS_TEXTURE_WIDTH)))
	pf.usage_bits = RenderingDevice.TEXTURE_USAGE_STORAGE_BIT | RenderingDevice.TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice.TEXTURE_USAGE_CAN_UPDATE_BIT | RenderingDevice.TEXTURE_USAGE_CAN_COPY_FROM_BIT | RenderingDevice.TEXTURE_USAGE_CAN_COPY_TO_BIT
	_posimg_rid = rd.texture_create(pf, RDTextureView.new(), [])
	if not _posimg_rid.is_valid():
		return false
	rd.texture_clear(_posimg_rid, Color(0, 0, 0, 0), 0, 1, 0, 1)
	field_texture.texture_rd_rid = _field_rid
	position_texture.texture_rd_rid = _posimg_rid
	for name in KERNELS:
		if not _make_kernel(name):
			return false
	# The same grid kernel again, reading the finished positions instead of the predicted ones.
	var k: Dictionary = _kernels["build_grid"]
	_alt_build_set = _make_set(k["shader"], [[B_PRED, "pos"], [B_COUNTS, "counts"], [B_ITEMS, "items"]])
	if not _alt_build_set.is_valid():
		return false
	ready_on_gpu = error == ""
	return ready_on_gpu


func _new_buffer(key: String, size: int) -> bool:
	size = maxi(16, size)
	var rid := rd.storage_buffer_create(size)
	if not rid.is_valid():
		return false
	rd.buffer_clear(rid, 0, size)
	_buffers[key] = rid
	return true


func _make_kernel(name: String) -> bool:
	var spirv := _load_spirv(name)
	if spirv == null:
		return false
	var shader := rd.shader_create_from_spirv(spirv)
	if not shader.is_valid():
		error = "shader %s could not be created" % name
		return false
	var entries := []
	for b in KERNELS[name]:
		entries.append([b, _buffer_key(b)])
	var uset := _make_set(shader, entries)
	var pipeline := rd.compute_pipeline_create(shader)
	if not uset.is_valid() or not pipeline.is_valid():
		error = "kernel %s could not be created" % name
		return false
	_kernels[name] = {"shader": shader, "pipeline": pipeline, "set": uset}
	return true


func _buffer_key(binding: int) -> String:
	match binding:
		B_POS: return "pos"
		B_VEL: return "vel"
		B_PRED: return "pred"
		B_DPOS: return "dpos"
		B_LAMBDA: return "lambda"
		B_VTMP: return "vtmp"
		B_COUNTS: return "counts"
		B_ITEMS: return "items"
		B_COLLIDERS: return "colliders"
		B_FORCES: return "forces"
		B_FIELD: return "field"
		B_POSIMG: return "posimg"
	return ""


func _make_set(shader: RID, entries: Array) -> RID:
	var uniforms: Array[RDUniform] = []
	var u := RDUniform.new()
	u.uniform_type = RenderingDevice.UNIFORM_TYPE_STORAGE_BUFFER
	u.binding = B_PARAMS
	u.add_id(_buffers["params"])
	uniforms.append(u)
	for e in entries:
		var uu := RDUniform.new()
		uu.binding = e[0]
		if e[1] == "field":
			uu.uniform_type = RenderingDevice.UNIFORM_TYPE_IMAGE
			uu.add_id(_field_rid)
		elif e[1] == "posimg":
			uu.uniform_type = RenderingDevice.UNIFORM_TYPE_IMAGE
			uu.add_id(_posimg_rid)
		else:
			uu.uniform_type = RenderingDevice.UNIFORM_TYPE_STORAGE_BUFFER
			uu.add_id(_buffers[e[1]])
		uniforms.append(uu)
	return rd.uniform_set_create(uniforms, shader, 0)


## The compiled shader: the imported resource when it exists, else compiled from the text (editor, tests).
func _load_spirv(name: String) -> RDShaderSPIRV:
	var path := SHADER_DIR + name + ".glsl"
	if ResourceLoader.exists(path, "RDShaderFile"):
		var file := load(path) as RDShaderFile
		if file != null:
			var spirv := file.get_spirv()
			if spirv.compile_error_compute == "":
				return spirv
	var text := _read_with_includes(path)
	if text == "":
		error = "shader %s not found" % path
		return null
	var src := RDShaderSource.new()
	src.language = RenderingDevice.SHADER_LANGUAGE_GLSL
	src.source_compute = text
	var compiled := rd.shader_compile_spirv_from_source(src)
	if compiled.compile_error_compute != "":
		error = "shader %s: %s" % [name, compiled.compile_error_compute]
		return null
	return compiled


static func _read_with_includes(path: String) -> String:
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		return ""
	var out := PackedStringArray()
	for line in f.get_as_text().split("\n"):
		var t := line.strip_edges()
		if t.begins_with("#[compute]"):
			continue
		if t.begins_with("#include"):
			var q1 := t.find("\"")
			var q2 := t.rfind("\"")
			out.append(_read_with_includes(t.substr(q1 + 1, q2 - q1 - 1)))
			continue
		out.append(line)
	return "\n".join(out)


func spawn(positions: PackedVector3Array, velocities: PackedVector3Array) -> void:
	var i := 0
	var count := positions.size()
	while i < count:
		var run := mini(count - i, capacity - next_slot)
		var p := PackedFloat32Array()
		var v := PackedFloat32Array()
		p.resize(run * 4)
		v.resize(run * 4)
		for k in run:
			var q := positions[i + k]
			if dim == 2:
				q.z = bmin.z
			p[k * 4] = q.x
			p[k * 4 + 1] = q.y
			p[k * 4 + 2] = q.z
			p[k * 4 + 3] = 1.0
			var w := velocities[i + k] if i + k < velocities.size() else Vector3.ZERO
			v[k * 4] = w.x
			v[k * 4 + 1] = w.y
			v[k * 4 + 2] = w.z
		_pending.append([next_slot, p.to_byte_array(), v.to_byte_array()])
		high_water = maxi(high_water, next_slot + run)
		next_slot = (next_slot + run) % capacity
		i += run
	spawned_total += count


func step(delta: float) -> void:
	if not ready_on_gpu and error != "":
		return
	var chunks := _pending
	_pending = []
	RenderingServer.call_on_render_thread(_gpu_step.bind(delta, chunks, encode_colliders(colliders).to_byte_array(), colliders.size(), high_water))


func _params_bytes(dt: float, n_colliders: int, n_particles: int) -> PackedByteArray:
	var b := PackedByteArray()
	b.resize(PARAM_BYTES)
	b.fill(0)
	b.encode_float(0, grid_origin.x)
	b.encode_float(4, grid_origin.y)
	b.encode_float(8, grid_origin.z)
	b.encode_float(12, h)
	b.encode_s32(16, grid_dim.x)
	b.encode_s32(20, grid_dim.y)
	b.encode_s32(24, grid_dim.z)
	b.encode_s32(28, cell_cap)
	b.encode_float(32, bmin.x)
	b.encode_float(36, bmin.y)
	b.encode_float(40, bmin.z)
	b.encode_float(44, dt)
	b.encode_float(48, bmax.x)
	b.encode_float(52, bmax.y)
	b.encode_float(56, bmax.z)
	b.encode_float(60, h)
	b.encode_float(64, gravity.x)
	b.encode_float(68, gravity.y)
	b.encode_float(72, gravity.z)
	b.encode_float(76, max_speed)
	b.encode_float(80, rho0)
	b.encode_float(84, mass)
	b.encode_float(88, relax_eps)
	b.encode_float(92, tensile_k)
	b.encode_float(96, tensile_ref)
	b.encode_float(100, settings.viscosity)
	b.encode_float(104, settings.cohesion)
	b.encode_float(108, settings.damping)
	b.encode_float(112, spacing)
	b.encode_float(116, spacing * 0.5)
	b.encode_float(120, settings.wall_friction)
	b.encode_float(124, spacing * 0.5)
	b.encode_s32(128, n_particles)
	b.encode_s32(132, n_colliders)
	b.encode_s32(136, dim)
	b.encode_s32(140, FLAG_KILL_BELOW if kill_below else 0)
	b.encode_float(144, poly6_coef)
	b.encode_float(148, spiky_coef)
	b.encode_float(152, 1.0)
	b.encode_float(156, float(neighbours_at_rest))
	b.encode_float(160, voxel)
	b.encode_float(164, field_radius)
	b.encode_float(168, field_norm)
	b.encode_float(172, force_scale)
	b.encode_s32(176, field_dim.x)
	b.encode_s32(180, field_dim.y)
	b.encode_s32(184, field_dim.z)
	b.encode_float(192, bmin.x)
	b.encode_float(196, bmin.y)
	b.encode_float(200, bmin.z)
	return b


func _dispatch(cl: int, kernel: String, groups: Vector3i, uset := RID()) -> void:
	var k: Dictionary = _kernels[kernel]
	rd.compute_list_bind_compute_pipeline(cl, k["pipeline"])
	rd.compute_list_bind_uniform_set(cl, uset if uset.is_valid() else k["set"], 0)
	rd.compute_list_dispatch(cl, groups.x, groups.y, groups.z)
	rd.compute_list_add_barrier(cl)


func _gpu_step(delta: float, chunks: Array, collider_bytes: PackedByteArray, n_colliders: int, n_particles: int) -> void:
	if not ready_on_gpu:
		return
	var dt := delta / float(substeps)
	rd.buffer_update(_buffers["params"], 0, PARAM_BYTES, _params_bytes(dt, n_colliders, n_particles))
	if n_colliders > 0:
		rd.buffer_update(_buffers["colliders"], 0, n_colliders * 128, collider_bytes.slice(0, n_colliders * 128))
	for c in chunks:
		var start: int = c[0]
		var pb: PackedByteArray = c[1]
		var vb: PackedByteArray = c[2]
		rd.buffer_update(_buffers["pos"], start * 16, pb.size(), pb)
		rd.buffer_update(_buffers["vel"], start * 16, vb.size(), vb)
	var gp := Vector3i(maxi(1, ceili(n_particles / 64.0)), 1, 1)
	var gc := Vector3i(maxi(1, ceili(cell_count() / 64.0)), 1, 1)
	var gf := Vector3i(maxi(1, ceili(n_colliders * 8 / 64.0)), 1, 1)
	var cl := rd.compute_list_begin()
	_dispatch(cl, "clear_forces", gf)
	for s in substeps:
		_dispatch(cl, "predict", gp)
		_dispatch(cl, "clear_grid", gc)
		_dispatch(cl, "build_grid", gp)
		for it in iterations:
			_dispatch(cl, "lambda", gp)
			_dispatch(cl, "delta", gp)
			_dispatch(cl, "apply_delta", gp)
		_dispatch(cl, "finalize", gp)
		_dispatch(cl, "viscosity", gp)
	if want_field:
		_dispatch(cl, "clear_grid", gc)
		_dispatch(cl, "build_grid", gp, _alt_build_set)
		_dispatch(cl, "density_field", Vector3i(ceili(field_dim.x / 4.0), ceili(field_dim.y / 4.0), ceili(field_dim.z / 4.0)))
	if want_positions:
		_dispatch(cl, "export_positions", gp)
	rd.compute_list_end()
	if n_colliders > 0:
		rd.buffer_get_data_async(_buffers["forces"], _on_forces.bind(n_colliders), 0, n_colliders * 32)


func _on_forces(data: PackedByteArray, n_colliders: int) -> void:
	if _impulse_acc.size() != n_colliders * 6:
		_impulse_acc.resize(n_colliders * 6)
		_impulse_acc.fill(0.0)
	var scale := 1.0 / force_scale
	for k in n_colliders:
		for c in 6:
			_impulse_acc[k * 6 + c] += data.decode_s32((k * 8 + c) * 4) * scale
	force_callbacks += 1


func take_collider_forces(tick_delta: float) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	out.resize(_impulse_acc.size())
	for k in out.size():
		out[k] = _impulse_acc[k] / maxf(tick_delta, 1e-6)
	_impulse_acc.fill(0.0)
	return out


func read_positions() -> PackedVector3Array:
	var out := PackedVector3Array()
	if rd == null or not ready_on_gpu:
		return out
	var data := rd.buffer_get_data(_buffers["pos"], 0, high_water * 16)
	for i in high_water:
		if data.decode_float(i * 16 + 12) > 0.5:
			out.append(Vector3(data.decode_float(i * 16), data.decode_float(i * 16 + 4), data.decode_float(i * 16 + 8)))
	return out


func read_velocities() -> PackedVector3Array:
	var out := PackedVector3Array()
	if rd == null or not ready_on_gpu:
		return out
	var pos := rd.buffer_get_data(_buffers["pos"], 0, high_water * 16)
	var vel := rd.buffer_get_data(_buffers["vel"], 0, high_water * 16)
	for i in high_water:
		if pos.decode_float(i * 16 + 12) > 0.5:
			out.append(Vector3(vel.decode_float(i * 16), vel.decode_float(i * 16 + 4), vel.decode_float(i * 16 + 8)))
	return out


func free_resources() -> void:
	if rd == null or _freed:
		return
	_freed = true
	RenderingServer.call_on_render_thread(_free_gpu)


func _free_gpu() -> void:
	# The textures wrapping the RIDs must let go first, or the renderer keeps using freed memory.
	field_texture.texture_rd_rid = RID()
	position_texture.texture_rd_rid = RID()
	if _alt_build_set.is_valid() and rd.uniform_set_is_valid(_alt_build_set):
		rd.free_rid(_alt_build_set)
	for name in _kernels:
		var k: Dictionary = _kernels[name]
		if k["set"].is_valid() and rd.uniform_set_is_valid(k["set"]):
			rd.free_rid(k["set"])
		rd.free_rid(k["pipeline"])
		rd.free_rid(k["shader"])
	_kernels.clear()
	for key in _buffers:
		rd.free_rid(_buffers[key])
	_buffers.clear()
	if _field_rid.is_valid():
		rd.free_rid(_field_rid)
		_field_rid = RID()
	if _posimg_rid.is_valid():
		rd.free_rid(_posimg_rid)
		_posimg_rid = RID()
	_alt_build_set = RID()
	ready_on_gpu = false


func is_gpu() -> bool:
	return true
