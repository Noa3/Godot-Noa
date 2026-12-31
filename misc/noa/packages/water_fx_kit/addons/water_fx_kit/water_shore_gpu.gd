class_name WaterShoreGpu
extends RefCounted
## The compute side of WaterShore3D: a pool of tracers (spray, foam, bubbles) that is filled by the sites where the
## waves hit the ground and moved by a second kernel. Nothing here touches nodes, so the test can run it alone.

const B_PARAMS := 0
const B_SITES := 1
const B_ACC := 2
const B_COUNTER := 3
const B_POS := 4
const B_VEL := 5
const B_IMAGE := 6

const KERNELS := {
	"shore_emit": [B_PARAMS, B_SITES, B_ACC, B_COUNTER, B_POS, B_VEL],
	"shore_step": [B_PARAMS, B_POS, B_VEL, B_IMAGE],
}

const PARAM_FLOATS := 64

var rd: RenderingDevice
var capacity := 2048
var max_sites := 512
var failed := false
var ready_on_gpu := false
var error := ""
## Tracer positions as a texture (256 per row): xyz, w = kind + fade. For the drawing shader.
var position_texture: Texture2DRD
## Number of dispatches that have run (diagnostics).
var updates := 0

var _params_rid := RID()
var _sites_rid := RID()
var _acc_rid := RID()
var _counter_rid := RID()
var _pos_rid := RID()
var _vel_rid := RID()
var _image_rid := RID()
var _kernels := {}
var _freed := false
var _readback := PackedByteArray()
var _readback_vel := PackedByteArray()


static func is_supported() -> bool:
	return RenderingServer.get_rendering_device() != null


func rows() -> int:
	return ceili(capacity / 256.0)


func setup(tracer_capacity: int, site_capacity: int) -> bool:
	rd = RenderingServer.get_rendering_device()
	if rd == null:
		error = "no RenderingDevice (Compatibility renderer or headless)"
		failed = true
		return false
	capacity = maxi(256, ceili(tracer_capacity / 256.0) * 256)
	max_sites = maxi(16, site_capacity)
	position_texture = Texture2DRD.new()
	RenderingServer.call_on_render_thread(_create)
	return true


func _create() -> void:
	if not _create_inner():
		failed = true
		ready_on_gpu = false
		if error == "":
			error = "could not create the GPU resources (out of video memory?)"
		push_error("Water FX: %s." % error)
		_free_gpu()


func _create_inner() -> bool:
	_params_rid = rd.storage_buffer_create(PARAM_FLOATS * 4)
	_sites_rid = rd.storage_buffer_create(max_sites * 32)
	_acc_rid = rd.storage_buffer_create(max_sites * 4)
	_counter_rid = rd.storage_buffer_create(16)
	_pos_rid = rd.storage_buffer_create(capacity * 16)
	_vel_rid = rd.storage_buffer_create(capacity * 16)
	for rid in [_params_rid, _sites_rid, _acc_rid, _counter_rid, _pos_rid, _vel_rid]:
		if not rid.is_valid():
			return false
	rd.buffer_clear(_acc_rid, 0, max_sites * 4)
	rd.buffer_clear(_counter_rid, 0, 16)
	rd.buffer_clear(_pos_rid, 0, capacity * 16)
	rd.buffer_clear(_vel_rid, 0, capacity * 16)
	var tf := RDTextureFormat.new()
	tf.texture_type = RenderingDevice.TEXTURE_TYPE_2D
	tf.format = RenderingDevice.DATA_FORMAT_R32G32B32A32_SFLOAT
	tf.width = 256
	tf.height = rows()
	tf.usage_bits = RenderingDevice.TEXTURE_USAGE_STORAGE_BIT | RenderingDevice.TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice.TEXTURE_USAGE_CAN_COPY_FROM_BIT | RenderingDevice.TEXTURE_USAGE_CAN_COPY_TO_BIT
	_image_rid = rd.texture_create(tf, RDTextureView.new(), [])
	if not _image_rid.is_valid():
		return false
	rd.texture_clear(_image_rid, Color(0, 0, 0, 0), 0, 1, 0, 1)
	for k in KERNELS:
		if not _make_kernel(k):
			return false
	position_texture.texture_rd_rid = _image_rid
	ready_on_gpu = error == ""
	return ready_on_gpu


func _buffer_for(binding: int) -> RID:
	match binding:
		B_PARAMS: return _params_rid
		B_SITES: return _sites_rid
		B_ACC: return _acc_rid
		B_COUNTER: return _counter_rid
		B_POS: return _pos_rid
		B_VEL: return _vel_rid
	return RID()


func _make_kernel(kernel: String) -> bool:
	var spirv := WaterFxShaders.load_spirv(rd, kernel)
	if spirv == null:
		error = "shader %s could not be compiled" % kernel
		return false
	var shader := rd.shader_create_from_spirv(spirv)
	if not shader.is_valid():
		error = "shader %s could not be created" % kernel
		return false
	var uniforms: Array[RDUniform] = []
	for b in KERNELS[kernel]:
		var u := RDUniform.new()
		u.binding = b
		if b == B_IMAGE:
			u.uniform_type = RenderingDevice.UNIFORM_TYPE_IMAGE
			u.add_id(_image_rid)
		else:
			u.uniform_type = RenderingDevice.UNIFORM_TYPE_STORAGE_BUFFER
			u.add_id(_buffer_for(b))
		uniforms.append(u)
	var uset := rd.uniform_set_create(uniforms, shader, 0)
	var pipeline := rd.compute_pipeline_create(shader)
	if not uset.is_valid() or not pipeline.is_valid():
		error = "kernel %s could not be created" % kernel
		return false
	_kernels[kernel] = {"shader": shader, "pipeline": pipeline, "set": uset}
	return true


## Queues one step: new constants, and the site list if given (two vec4 per site: position, normal).
func update(params: PackedFloat32Array, site_data: PackedFloat32Array = PackedFloat32Array(), clear_acc := false) -> void:
	if failed or _freed:
		return
	RenderingServer.call_on_render_thread(_run.bind(params, site_data, clear_acc))


func _run(params: PackedFloat32Array, site_data: PackedFloat32Array, clear_acc: bool) -> void:
	if not ready_on_gpu or _freed:
		return
	var pb := params.to_byte_array()
	rd.buffer_update(_params_rid, 0, mini(pb.size(), PARAM_FLOATS * 4), pb)
	if site_data.size() > 0:
		var sb := site_data.to_byte_array()
		rd.buffer_update(_sites_rid, 0, mini(sb.size(), max_sites * 32), sb)
	if clear_acc:
		rd.buffer_clear(_acc_rid, 0, max_sites * 4)
	var list := rd.compute_list_begin()
	_dispatch(list, "shore_emit", ceili(max_sites / 64.0))
	rd.compute_list_add_barrier(list)
	_dispatch(list, "shore_step", ceili(capacity / 64.0))
	rd.compute_list_end()
	updates += 1


func _dispatch(list: int, kernel: String, groups: int) -> void:
	var k: Dictionary = _kernels[kernel]
	rd.compute_list_bind_compute_pipeline(list, k["pipeline"])
	rd.compute_list_bind_uniform_set(list, k["set"], 0)
	rd.compute_list_dispatch(list, groups, 1, 1)


## Number of live tracers per kind: [spray, foam, bubbles]. For tests; blocks until the render thread has answered.
func count_tracers() -> Array[int]:
	_readback = PackedByteArray()
	_readback_vel = PackedByteArray()
	RenderingServer.call_on_render_thread(func() -> void:
		if ready_on_gpu:
			_readback = rd.buffer_get_data(_pos_rid)
			_readback_vel = rd.buffer_get_data(_vel_rid))
	var out: Array[int] = [0, 0, 0]
	var life := _readback.to_float32_array()
	var kinds := _readback_vel.to_float32_array()
	for i in capacity:
		if i * 4 + 3 >= life.size() or i * 4 + 3 >= kinds.size():
			break
		if life[i * 4 + 3] > 0.0:
			var k := int(kinds[i * 4 + 3] + 0.5) - 1
			if k >= 0 and k < 3:
				out[k] += 1
	return out


func free_resources() -> void:
	if _freed:
		return
	_freed = true
	if position_texture != null:
		position_texture.texture_rd_rid = RID()
	if rd == null:
		return
	RenderingServer.call_on_render_thread(_free_gpu)


func _free_gpu() -> void:
	ready_on_gpu = false
	if position_texture != null:
		position_texture.texture_rd_rid = RID()
	for k in _kernels:
		var d: Dictionary = _kernels[k]
		if d["set"].is_valid() and rd.uniform_set_is_valid(d["set"]):
			rd.free_rid(d["set"])
		rd.free_rid(d["pipeline"])
		rd.free_rid(d["shader"])
	_kernels.clear()
	for rid in [_params_rid, _sites_rid, _acc_rid, _counter_rid, _pos_rid, _vel_rid, _image_rid]:
		if rid.is_valid():
			rd.free_rid(rid)
	_params_rid = RID()
	_sites_rid = RID()
	_acc_rid = RID()
	_counter_rid = RID()
	_pos_rid = RID()
	_vel_rid = RID()
	_image_rid = RID()
