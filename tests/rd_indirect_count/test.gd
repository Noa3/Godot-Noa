extends SceneTree
# Needs a real GPU (local RenderingDevice). Run from this folder:
#   godot --path . --script test.gd
# Draws 16 one-pixel-wide columns with ONE indirect draw whose count (7) lives in a GPU buffer.
# Entries 7..15 are zero-sized draws, so the result is the same with and without
# SUPPORTS_DRAW_INDIRECT_COUNT. Expected: columns 0..6 white, 7..15 black. Exit code 0 = pass.

const VERTEX := """
#version 450
void main() {
	// Column gl_InstanceIndex of 16, full height, two triangles.
	float x0 = -1.0 + 2.0 * float(gl_InstanceIndex) / 16.0;
	float x1 = x0 + 2.0 / 16.0;
	vec2 p[6] = vec2[](vec2(x0, -1.0), vec2(x1, -1.0), vec2(x0, 1.0), vec2(x0, 1.0), vec2(x1, -1.0), vec2(x1, 1.0));
	gl_Position = vec4(p[gl_VertexIndex], 0.0, 1.0);
}
"""

const FRAGMENT := """
#version 450
layout(location = 0) out vec4 frag_color;
void main() {
	frag_color = vec4(1.0);
}
"""

func _init() -> void:
	var rd := RenderingServer.create_local_rendering_device()
	if rd == null:
		print("SKIP: no local RenderingDevice (no GPU)")
		quit(0)
		return
	var supported := rd.has_feature(RenderingDevice.SUPPORTS_DRAW_INDIRECT_COUNT)
	print("SUPPORTS_DRAW_INDIRECT_COUNT = ", supported)

	var fmt := RDTextureFormat.new()
	fmt.width = 16
	fmt.height = 1
	fmt.format = RenderingDevice.DATA_FORMAT_R8G8B8A8_UNORM
	fmt.usage_bits = RenderingDevice.TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | RenderingDevice.TEXTURE_USAGE_CAN_COPY_FROM_BIT
	var tex := rd.texture_create(fmt, RDTextureView.new())
	var fb := rd.framebuffer_create([tex])

	var src := RDShaderSource.new()
	src.source_vertex = VERTEX
	src.source_fragment = FRAGMENT
	var spirv := rd.shader_compile_spirv_from_source(src)
	if spirv.compile_error_vertex != "" or spirv.compile_error_fragment != "":
		push_error("shader error: " + spirv.compile_error_vertex + spirv.compile_error_fragment)
		quit(1)
		return
	var shader := rd.shader_create_from_spirv(spirv)

	var vertex_format := RenderingDevice.INVALID_FORMAT_ID
	var blend := RDPipelineColorBlendState.new()
	blend.attachments.append(RDPipelineColorBlendStateAttachment.new())
	var pipeline := rd.render_pipeline_create(shader, rd.framebuffer_get_format(fb), vertex_format,
			RenderingDevice.RENDER_PRIMITIVE_TRIANGLES, RDPipelineRasterizationState.new(),
			RDPipelineMultisampleState.new(), RDPipelineDepthStencilState.new(), blend)

	# 16 commands {vertexCount, instanceCount, firstVertex, firstInstance}; only the first 7 are real.
	var commands := PackedInt32Array()
	for i in 16:
		commands.append_array(PackedInt32Array([6 if i < 7 else 0, 1, 0, i]))
	var command_buffer := rd.storage_buffer_create(commands.to_byte_array().size(), commands.to_byte_array(), RenderingDevice.STORAGE_BUFFER_USAGE_DISPATCH_INDIRECT)
	var count := PackedInt32Array([7])
	var count_buffer := rd.storage_buffer_create(4, count.to_byte_array(), RenderingDevice.STORAGE_BUFFER_USAGE_DISPATCH_INDIRECT)

	var dl := rd.draw_list_begin(fb, RenderingDevice.DRAW_CLEAR_ALL, PackedColorArray([Color(0, 0, 0, 1)]))
	rd.draw_list_bind_render_pipeline(dl, pipeline)
	rd.draw_list_draw_indirect_count(dl, false, command_buffer, 0, count_buffer, 0, 16, 16)
	rd.draw_list_end()
	rd.submit()
	rd.sync()

	var data := rd.texture_get_data(tex, 0)
	var ok := true
	for x in 16:
		var white := data[x * 4] > 200
		var expected := x < 7
		if white != expected:
			ok = false
		print("column ", x, " ", "white" if white else "black", "" if white == expected else "  <-- WRONG")
	# Free everything explicitly, in dependency order, before the device goes away.
	for rid in [pipeline, fb, tex, shader, command_buffer, count_buffer]:
		rd.free_rid(rid)
	rd.free()
	print("PASS" if ok else "FAIL")
	quit(0 if ok else 1)
