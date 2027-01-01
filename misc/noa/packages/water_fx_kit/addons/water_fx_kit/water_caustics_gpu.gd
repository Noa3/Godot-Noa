class_name WaterCausticsGpu
extends RefCounted
## The compute side of WaterCaustics3D: three kernels on the main RenderingDevice that turn the waves and the floor
## into a map of focused sunlight. Nothing here touches nodes, so the test can run it alone.
##
## Beams from the sun are refracted at the wave surface, fall to the floor and add their light to the nearest
## cells. The same beams through flat water give a reference; the map holds the ratio of the two.

const B_PARAMS := 0
const B_WAVY := 1
const B_FLAT := 2
const B_FLOOR := 3
const B_RESULT := 4

const KERNELS := {
	"caustics_clear": [B_PARAMS, B_WAVY, B_FLAT],
	"caustics_splat": [B_PARAMS, B_WAVY, B_FLAT, B_FLOOR],
	"caustics_resolve": [B_PARAMS, B_WAVY, B_FLAT, B_RESULT],
}

const PARAM_FLOATS := 64

var rd: RenderingDevice
var cells := 256
var floor_cells := 48
var failed := false
var ready_on_gpu := false
var error := ""
## Number of dispatches that have run (diagnostics).
var updates := 0

var _params_rid := RID()
var _wavy_rid := RID()
var _flat_rid := RID()
var _floor_rid := RID()
var _result_rid := RID()
var _kernels := {}
var _freed := false
var _readback := PackedByteArray()


static func is_supported() -> bool:
	return RenderingServer.get_rendering_device() != null


## Result texture of the last dispatch (valid on the render thread only).
func result_texture() -> RID:
	return _result_rid


func setup(map_cells: int, floor_map_cells: int) -> bool:
	rd = RenderingServer.get_rendering_device()
	if rd == null:
		error = "no RenderingDevice (Compatibility renderer or headless)"
		failed = true
		return false
	cells = maxi(16, map_cells)
	floor_cells = maxi(4, floor_map_cells)
	RenderingServer.call_on_render_thread(_create)
	return true


func _create() -> void:
	if not _create_inner():
		failed = true
		ready_on_gpu = false
		if error == "":
			error = "could not create the GPU resources (out of video memory?)"
		push_error("Water FX: %s. The caustics map needs about %d MB." % [error, (cells * cells * 10) / 1048576 + 1])
		_free_gpu()


func _create_inner() -> bool:
	_params_rid = rd.storage_buffer_create(PARAM_FLOATS * 4)
	_wavy_rid = rd.storage_buffer_create(cells * cells * 4)
	_flat_rid = rd.storage_buffer_create(cells * cells * 4)
	if not (_params_rid.is_valid() and _wavy_rid.is_valid() and _flat_rid.is_valid()):
		return false
	var ff := RDTextureFormat.new()
	ff.texture_type = RenderingDevice.TEXTURE_TYPE_2D
	ff.format = RenderingDevice.DATA_FORMAT_R32_SFLOAT
	ff.width = floor_cells
	ff.height = floor_cells
	ff.usage_bits = RenderingDevice.TEXTURE_USAGE_STORAGE_BIT | RenderingDevice.TEXTURE_USAGE_CAN_UPDATE_BIT | RenderingDevice.TEXTURE_USAGE_CAN_COPY_TO_BIT
	_floor_rid = rd.texture_create(ff, RDTextureView.new(), [])
	var rf := RDTextureFormat.new()
	rf.texture_type = RenderingDevice.TEXTURE_TYPE_2D
	rf.format = RenderingDevice.DATA_FORMAT_R16_SFLOAT
	rf.width = cells
	rf.height = cells
	rf.usage_bits = RenderingDevice.TEXTURE_USAGE_STORAGE_BIT | RenderingDevice.TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice.TEXTURE_USAGE_CAN_COPY_FROM_BIT | RenderingDevice.TEXTURE_USAGE_CAN_COPY_TO_BIT
	_result_rid = rd.texture_create(rf, RDTextureView.new(), [])
	if not (_floor_rid.is_valid() and _result_rid.is_valid()):
		return false
	rd.texture_clear(_result_rid, Color(0, 0, 0, 0), 0, 1, 0, 1)
	rd.texture_clear(_floor_rid, Color(-1000, 0, 0, 0), 0, 1, 0, 1)
	for k in KERNELS:
		if not _make_kernel(k):
			return false
	ready_on_gpu = error == ""
	return ready_on_gpu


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
		match b:
			B_PARAMS:
				u.uniform_type = RenderingDevice.UNIFORM_TYPE_STORAGE_BUFFER
				u.add_id(_params_rid)
			B_WAVY:
				u.uniform_type = RenderingDevice.UNIFORM_TYPE_STORAGE_BUFFER
				u.add_id(_wavy_rid)
			B_FLAT:
				u.uniform_type = RenderingDevice.UNIFORM_TYPE_STORAGE_BUFFER
				u.add_id(_flat_rid)
			B_FLOOR:
				u.uniform_type = RenderingDevice.UNIFORM_TYPE_IMAGE
				u.add_id(_floor_rid)
			B_RESULT:
				u.uniform_type = RenderingDevice.UNIFORM_TYPE_IMAGE
				u.add_id(_result_rid)
		uniforms.append(u)
	var uset := rd.uniform_set_create(uniforms, shader, 0)
	var pipeline := rd.compute_pipeline_create(shader)
	if not uset.is_valid() or not pipeline.is_valid():
		error = "kernel %s could not be created" % kernel
		return false
	_kernels[kernel] = {"shader": shader, "pipeline": pipeline, "set": uset}
	return true


## Queues one update: new constants, and the floor heights if given (floor_cells squared floats).
func update(params: PackedFloat32Array, floor_heights: PackedFloat32Array = PackedFloat32Array()) -> void:
	if failed or _freed:
		return
	RenderingServer.call_on_render_thread(_run.bind(params, floor_heights))


func _run(params: PackedFloat32Array, floor_heights: PackedFloat32Array) -> void:
	if not ready_on_gpu or _freed:
		return
	var pb := params.to_byte_array()
	rd.buffer_update(_params_rid, 0, mini(pb.size(), PARAM_FLOATS * 4), pb)
	if floor_heights.size() == floor_cells * floor_cells:
		rd.texture_update(_floor_rid, 0, floor_heights.to_byte_array())
	var list := rd.compute_list_begin()
	var n_groups := ceili(cells * cells / 64.0)
	_dispatch(list, "caustics_clear", n_groups, 1)
	rd.compute_list_add_barrier(list)
	_dispatch(list, "caustics_splat", ceili(cells * cells * 4 / 64.0), 1)
	rd.compute_list_add_barrier(list)
	_dispatch(list, "caustics_resolve", ceili(cells / 8.0), ceili(cells / 8.0))
	rd.compute_list_end()
	updates += 1


func _dispatch(list: int, kernel: String, gx: int, gy: int) -> void:
	var k: Dictionary = _kernels[kernel]
	rd.compute_list_bind_compute_pipeline(list, k["pipeline"])
	rd.compute_list_bind_uniform_set(list, k["set"], 0)
	rd.compute_list_dispatch(list, gx, gy, 1)


## The map as floats (cells squared), for tests. Blocks until the render thread has answered.
func read_map() -> PackedFloat32Array:
	_readback = PackedByteArray()
	RenderingServer.call_on_render_thread(func() -> void:
		if ready_on_gpu:
			_readback = rd.texture_get_data(_result_rid, 0))
	var out := PackedFloat32Array()
	out.resize(cells * cells)
	# R16F to float: decode by hand, the byte array is raw half floats.
	var i := 0
	while i < cells * cells and (i * 2 + 1) < _readback.size():
		out[i] = _half_to_float(_readback[i * 2] | (_readback[i * 2 + 1] << 8))
		i += 1
	return out


static func _half_to_float(h: int) -> float:
	var s := -1.0 if (h & 0x8000) != 0 else 1.0
	var e := (h >> 10) & 0x1f
	var m := h & 0x3ff
	if e == 0:
		return s * m * pow(2.0, -24.0)
	if e == 31:
		return s * INF if m == 0 else NAN
	return s * (1.0 + m / 1024.0) * pow(2.0, e - 15)


func free_resources() -> void:
	if _freed:
		return
	_freed = true
	if rd == null:
		return
	RenderingServer.call_on_render_thread(_free_gpu)


func _free_gpu() -> void:
	ready_on_gpu = false
	for k in _kernels:
		var d: Dictionary = _kernels[k]
		if d["set"].is_valid() and rd.uniform_set_is_valid(d["set"]):
			rd.free_rid(d["set"])
		rd.free_rid(d["pipeline"])
		rd.free_rid(d["shader"])
	_kernels.clear()
	for rid in [_params_rid, _wavy_rid, _flat_rid, _floor_rid, _result_rid]:
		if rid.is_valid():
			rd.free_rid(rid)
	_params_rid = RID()
	_wavy_rid = RID()
	_flat_rid = RID()
	_floor_rid = RID()
	_result_rid = RID()
