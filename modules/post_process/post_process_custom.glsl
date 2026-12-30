#[compute]

#version 450

#VERSION_DEFINES

#extension GL_EXT_samplerless_texture_functions : enable

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

/* SET 0: GLOBAL DATA */

#include "../../servers/rendering/renderer_rd/shaders/samplers_inc.glsl"

layout(set = 0, binding = 2, std430) restrict readonly buffer GlobalShaderUniformData {
	vec4 data[];
}
global_shader_uniforms;

/* SET 1: IMAGES AND PASS DATA */

layout(set = 1, binding = 0) uniform texture2D color_texture;
layout(rgba16f, set = 1, binding = 1) uniform restrict writeonly image2D dest_color;
layout(set = 1, binding = 2) uniform texture2D depth_texture;

layout(set = 1, binding = 3, std140) uniform PassData {
	mat4 inv_projection;
	mat4 inv_view;
	vec2 size;
	vec2 pixel_size;
	float time;
	float intensity;
	float source_scale; // Colour buffer to real colour (the luminance multiplier of the renderer).
	float dest_scale; // Real colour to colour buffer.
}
pass_data;

/* SET 2: MATERIAL */

#ifdef MATERIAL_UNIFORMS_USED
/* clang-format off */
layout(set = 2, binding = 0, std140) uniform MaterialUniforms {
#MATERIAL_UNIFORMS
} material;
/* clang-format on */
#endif

#GLOBALS

void main() {
	ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pixel, ivec2(pass_data.size)))) {
		return;
	}

	vec2 uv = (vec2(pixel) + 0.5) * pass_data.pixel_size;
	vec4 source_color = texelFetch(color_texture, pixel, 0);
	source_color.rgb *= pass_data.source_scale;
	vec4 color = source_color;
	float depth = texelFetch(depth_texture, pixel, 0).r;

	vec4 view_position_h = pass_data.inv_projection * vec4(uv * 2.0 - 1.0, depth, 1.0);
	vec3 view_position = view_position_h.xyz / view_position_h.w;
	float linear_depth = -view_position.z;

	{
#CODE : PROCESS
	}

	color.a = source_color.a; // The alpha channel is not part of the effect.
	color = mix(source_color, color, clamp(pass_data.intensity, 0.0, 1.0));
	color.rgb *= pass_data.dest_scale;
	imageStore(dest_color, pixel, color);
}
