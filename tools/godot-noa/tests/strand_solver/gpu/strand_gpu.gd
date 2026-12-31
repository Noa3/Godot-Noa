# GPU version of the strand solver (prototype): one compute invocation per strand, all substeps in one dispatch.
# Needs a RenderingDevice (a window with Vulkan; not --headless). Strands of up to 32 particles, stretch solved
# directly, bending as optional Gauss-Seidel sweeps.
class_name StrandGPU
extends RefCounted

const MAX_N := 32

var rd: RenderingDevice
var shader: RID
var pipeline: RID
var uniform_set: RID
var pos_buf: RID
var vel_buf: RID
var strands_buf: RID
var rest_buf: RID
var obst_buf: RID
var strand_count := 0
var particle_count := 0
var sphere_count := 0
var capsule_count := 0

var gravity := Vector3(0, -9.81, 0)
var wind := Vector3.ZERO
var drag := 0.0
var damping := 0.0
var stretch_compliance := 0.0
var bend_compliance := 1e-4
var friction := 0.5
var thickness := 0.0
var has_ground := false
var ground_y := 0.0
var substeps := 4
var newton := 1
var bend_sweeps := 0
var polish_sweeps := 0


func setup(p_rd: RenderingDevice, shader_path: String, positions: PackedVector3Array, inv_mass: PackedFloat32Array, offsets: PackedInt32Array) -> bool:
	rd = p_rd
	var file: RDShaderFile = load(shader_path)
	if file == null:
		return false
	var spirv := file.get_spirv()
	if spirv.compile_error_compute != "":
		push_error(spirv.compile_error_compute)
		return false
	shader = rd.shader_create_from_spirv(spirv)
	pipeline = rd.compute_pipeline_create(shader)
	strand_count = offsets.size() - 1
	particle_count = positions.size()
	var pos := PackedFloat32Array()
	pos.resize(particle_count * 4)
	var rest := PackedFloat32Array()
	rest.resize(particle_count * 2)
	for s in strand_count:
		for i in range(offsets[s], offsets[s + 1]):
			if offsets[s + 1] - offsets[s] > MAX_N:
				push_error("strand longer than %d" % MAX_N)
				return false
			pos[i * 4] = positions[i].x
			pos[i * 4 + 1] = positions[i].y
			pos[i * 4 + 2] = positions[i].z
			pos[i * 4 + 3] = inv_mass[i]
			if i + 1 < offsets[s + 1]:
				rest[i * 2] = positions[i].distance_to(positions[i + 1])
			if i + 2 < offsets[s + 1]:
				rest[i * 2 + 1] = positions[i].distance_to(positions[i + 2])
	pos_buf = rd.storage_buffer_create(pos.size() * 4, pos.to_byte_array())
	var vel := PackedFloat32Array()
	vel.resize(particle_count * 4)
	vel_buf = rd.storage_buffer_create(vel.size() * 4, vel.to_byte_array())
	strands_buf = rd.storage_buffer_create(offsets.size() * 4, offsets.to_byte_array())
	rest_buf = rd.storage_buffer_create(rest.size() * 4, rest.to_byte_array())
	set_obstacles(PackedVector3Array(), PackedFloat32Array(), PackedVector3Array(), PackedVector3Array(), PackedFloat32Array())
	return true


func set_obstacles(sphere_centers: PackedVector3Array, sphere_radii: PackedFloat32Array, cap_a: PackedVector3Array, cap_b: PackedVector3Array, cap_radii: PackedFloat32Array) -> void:
	var data := PackedFloat32Array()
	for i in sphere_centers.size():
		data.append_array([sphere_centers[i].x, sphere_centers[i].y, sphere_centers[i].z, sphere_radii[i]])
	for i in cap_a.size():
		data.append_array([cap_a[i].x, cap_a[i].y, cap_a[i].z, cap_radii[i], cap_b[i].x, cap_b[i].y, cap_b[i].z, 0.0])
	sphere_count = sphere_centers.size()
	capsule_count = cap_a.size()
	if data.is_empty():
		data.append_array([0.0, 0.0, 0.0, 0.0])
	if obst_buf.is_valid():
		if uniform_set.is_valid():
			rd.free_rid(uniform_set)
			uniform_set = RID()
		rd.free_rid(obst_buf)
	obst_buf = rd.storage_buffer_create(data.size() * 4, data.to_byte_array())
	_make_uniform_set()


func _make_uniform_set() -> void:
	var uniforms: Array[RDUniform] = []
	var bufs := [pos_buf, vel_buf, strands_buf, rest_buf, obst_buf]
	for i in bufs.size():
		var u := RDUniform.new()
		u.uniform_type = RenderingDevice.UNIFORM_TYPE_STORAGE_BUFFER
		u.binding = i
		u.add_id(bufs[i])
		uniforms.append(u)
	uniform_set = rd.uniform_set_create(uniforms, shader, 0)


var _pending := false


func set_roots(particles: PackedInt32Array, positions: PackedVector3Array) -> void:
	# Writes the xyz of the given particles; the inverse mass in w stays 0 for pinned roots.
	for k in particles.size():
		var bytes := PackedFloat32Array([positions[k].x, positions[k].y, positions[k].z]).to_byte_array()
		rd.buffer_update(pos_buf, particles[k] * 16, 12, bytes)


func step(dt: float) -> void:
	sync_gpu() # A local device allows one submission in flight.
	var h := dt / substeps
	var pc := PackedByteArray()
	pc.resize(96)
	pc.encode_float(0, gravity.x)
	pc.encode_float(4, gravity.y)
	pc.encode_float(8, gravity.z)
	pc.encode_float(12, h)
	pc.encode_float(16, wind.x)
	pc.encode_float(20, wind.y)
	pc.encode_float(24, wind.z)
	pc.encode_float(28, drag)
	pc.encode_float(32, damping)
	pc.encode_float(36, stretch_compliance / (h * h))
	pc.encode_float(40, bend_compliance / (h * h))
	pc.encode_float(44, friction)
	pc.encode_float(48, thickness)
	pc.encode_float(52, ground_y)
	pc.encode_u32(56, strand_count)
	pc.encode_u32(60, substeps)
	pc.encode_u32(64, newton)
	pc.encode_u32(68, bend_sweeps)
	pc.encode_u32(72, polish_sweeps)
	pc.encode_u32(76, sphere_count)
	pc.encode_u32(80, capsule_count)
	pc.encode_u32(84, 1 if has_ground else 0)
	var list := rd.compute_list_begin()
	rd.compute_list_bind_compute_pipeline(list, pipeline)
	rd.compute_list_bind_uniform_set(list, uniform_set, 0)
	rd.compute_list_set_push_constant(list, pc, pc.size())
	rd.compute_list_dispatch(list, (strand_count + 63) / 64, 1, 1)
	rd.compute_list_end()
	rd.submit()
	_pending = true


func sync_gpu() -> void:
	if _pending:
		rd.sync()
		_pending = false


func get_positions() -> PackedVector3Array:
	var bytes := rd.buffer_get_data(pos_buf)
	var f := bytes.to_float32_array()
	var out := PackedVector3Array()
	out.resize(particle_count)
	for i in particle_count:
		out[i] = Vector3(f[i * 4], f[i * 4 + 1], f[i * 4 + 2])
	return out
