class_name WaterCausticsEffect
extends CompositorEffect
## Brightens the sunlit floor under water with the caustics map. It runs after the opaque objects, on the colour
## the scene has already lit and shadowed, so albedo and ambient light are respected, and it comes before the water
## copies the screen for its refraction, so the refraction shows the pattern too.
##
## Forward+ only for now. The Compatibility renderer has no compositor effects, and the Mobile renderer keeps its
## colour buffer in a format that compute shaders cannot write (the effect then stays off and says why).

## The map to apply. Set by WaterCaustics3D.
var gpu: WaterCausticsGpu
## origin x, origin z, window size, water level.
var window := Vector4()
## colour (rgb) and strength.
var tint := Color(1, 1, 1, 1)
var fade_depth := 8.0
## Direction to the sun, and how much the screen-space test for objects in the way counts (0 to 1).
var sun_direction := Vector3.UP
var occlusion := 1.0
var occlusion_reach := 20.0
var occlusion_thickness := 6.0
var occlusion_steps := 14
## -1 or 1: whether the projection of this renderer maps screen y upside down onto depth.
var flip_y := 1.0
## Number of frames this effect has drawn into (diagnostics).
var frames_drawn := 0

const BLOCK_FLOATS := 16 * 3 + 4 * 5

var _rd: RenderingDevice
var _shader := RID()
var _pipeline := RID()
var _sampler := RID()
var _buffer := RID()
var _broken := false
## Why the effect does nothing, when it cannot work on this renderer.
var unsupported_reason := ""


func _init() -> void:
	# It has to run before the water copies the screen for its refraction. Forward+ copies the screen right after
	# the opaque pass (so post-opaque is the place); the Mobile renderer has no post-opaque callback but copies the
	# screen after the pre-transparent one.
	if RenderingServer.get_current_rendering_method() == "mobile":
		effect_callback_type = EFFECT_CALLBACK_TYPE_PRE_TRANSPARENT
	else:
		effect_callback_type = EFFECT_CALLBACK_TYPE_POST_OPAQUE
	needs_motion_vectors = false
	needs_normal_roughness = false
	access_resolved_depth = true
	access_resolved_color = true
	RenderingServer.call_on_render_thread(_init_render)


func _init_render() -> void:
	_rd = RenderingServer.get_rendering_device()
	if _rd == null:
		return
	var spirv := WaterFxShaders.load_spirv(_rd, "caustics_apply")
	if spirv == null:
		return
	_shader = _rd.shader_create_from_spirv(spirv)
	if _shader.is_valid():
		_pipeline = _rd.compute_pipeline_create(_shader)
	var sampler_state := RDSamplerState.new()
	sampler_state.min_filter = RenderingDevice.SAMPLER_FILTER_LINEAR
	sampler_state.mag_filter = RenderingDevice.SAMPLER_FILTER_LINEAR
	sampler_state.repeat_u = RenderingDevice.SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE
	sampler_state.repeat_v = RenderingDevice.SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE
	_sampler = _rd.sampler_create(sampler_state)
	_buffer = _rd.storage_buffer_create(BLOCK_FLOATS * 4)


func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE and _rd != null:
		# The effect is already going away: hand the ids over, not the object.
		RenderingServer.call_on_render_thread(WaterCausticsEffect._free_ids.bind(_rd, [_buffer, _sampler, _pipeline, _shader]))


static func _free_ids(rd: RenderingDevice, ids: Array) -> void:
	for rid: RID in ids:
		if rid.is_valid():
			rd.free_rid(rid)


func _render_callback(_type: int, render_data: RenderData) -> void:
	if _broken or not enabled or gpu == null or not gpu.ready_on_gpu or not _pipeline.is_valid() or tint.a <= 0.0:
		return
	var buffers := render_data.get_render_scene_buffers() as RenderSceneBuffersRD
	var scene := render_data.get_render_scene_data()
	if buffers == null or scene == null:
		return
	var size := buffers.get_internal_size()
	if size.x <= 0 or size.y <= 0:
		return
	var map := gpu.result_texture()
	if not map.is_valid():
		return
	var cam := scene.get_cam_transform()
	for view in buffers.get_view_count():
		var inv_proj := scene.get_view_projection(view).inverse()
		var block := PackedFloat32Array()
		block.resize(BLOCK_FLOATS)
		for c in 4:
			for r in 4:
				block[c * 4 + r] = inv_proj[c][r]
		var basis := cam.basis
		var o := cam.origin
		# column-major mat4: three basis columns and the origin
		for c in 3:
			var col := basis.x if c == 0 else (basis.y if c == 1 else basis.z)
			block[16 + c * 4] = col.x
			block[16 + c * 4 + 1] = col.y
			block[16 + c * 4 + 2] = col.z
			block[16 + c * 4 + 3] = 0.0
		block[16 + 12] = o.x
		block[16 + 13] = o.y
		block[16 + 14] = o.z
		block[16 + 15] = 1.0
		var clip := scene.get_view_projection(view) * Projection(cam.affine_inverse())
		for c in 4:
			for r in 4:
				block[32 + c * 4 + r] = clip[c][r]
		var v := PackedFloat32Array([window.x, window.y, window.z, window.w, tint.r, tint.g, tint.b, tint.a,
				fade_depth, size.x, size.y, flip_y, sun_direction.x, sun_direction.y, sun_direction.z, occlusion,
				occlusion_reach, occlusion_thickness, float(occlusion_steps), 0.0])
		for i in v.size():
			block[48 + i] = v[i]
		var bytes := block.to_byte_array()
		_rd.buffer_update(_buffer, 0, bytes.size(), bytes)

		var color := buffers.get_color_layer(view)
		var depth := buffers.get_depth_layer(view)
		var color_format := _rd.texture_get_format(color)
		if (color_format.usage_bits & RenderingDevice.TEXTURE_USAGE_STORAGE_BIT) == 0 or color_format.format != RenderingDevice.DATA_FORMAT_R16G16B16A16_SFLOAT:
			# The Mobile renderer keeps its colour buffer in a format that compute shaders cannot write.
			_broken = true
			unsupported_reason = "this renderer's colour buffer cannot be written by a compute shader (Mobile renderer)"
			push_warning("Water FX: %s; the caustics effect stays off." % unsupported_reason)
			return
		var u_color := RDUniform.new()
		u_color.uniform_type = RenderingDevice.UNIFORM_TYPE_IMAGE
		u_color.binding = 0
		u_color.add_id(color)
		var u_depth := RDUniform.new()
		u_depth.uniform_type = RenderingDevice.UNIFORM_TYPE_SAMPLER_WITH_TEXTURE
		u_depth.binding = 1
		u_depth.add_id(_sampler)
		u_depth.add_id(depth)
		var u_map := RDUniform.new()
		u_map.uniform_type = RenderingDevice.UNIFORM_TYPE_SAMPLER_WITH_TEXTURE
		u_map.binding = 2
		u_map.add_id(_sampler)
		u_map.add_id(map)
		var u_buf := RDUniform.new()
		u_buf.uniform_type = RenderingDevice.UNIFORM_TYPE_STORAGE_BUFFER
		u_buf.binding = 3
		u_buf.add_id(_buffer)
		var uset := UniformSetCacheRD.get_cache(_shader, 0, [u_color, u_depth, u_map, u_buf])
		var list := _rd.compute_list_begin()
		_rd.compute_list_bind_compute_pipeline(list, _pipeline)
		_rd.compute_list_bind_uniform_set(list, uset, 0)
		_rd.compute_list_dispatch(list, ceili(size.x / 8.0), ceili(size.y / 8.0), 1)
		_rd.compute_list_end()
	frames_drawn += 1
