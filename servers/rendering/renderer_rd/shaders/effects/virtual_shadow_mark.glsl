#[compute]

#version 450

#VERSION_DEFINES

// Godot-Noa: marks the pages of the sun's virtual shadow map that the depth buffer shows (stage 5, see
// docs/godot-noa/VIRTUAL_SHADOW_MAPS.md). The level and the page are worked out as scene_forward_virtual_shadow_inc.glsl does it.

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D source_depth;

// The header of the light storage's buffer, in vec4s: 0-2 view space to light space, 3 = level count, level scale,
// 5 + L = level L (z of the near plane, depth range, page size, texel size).
layout(set = 0, binding = 1, std430) buffer restrict readonly Header {
	vec4 header[21];
};

// One bit per page of a level's window (64 x 64 pages = 128 words), at the page's table index.
layout(set = 0, binding = 2, std430) buffer restrict MarkBuffer {
	uint marks[];
};

layout(push_constant, std430) uniform Params {
	mat4 inv_projection;
	ivec2 screen_size;
	int stride;
	uint pad;
}
params;

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy) * params.stride + params.stride / 2;
	if (any(greaterThanEqual(pos, params.screen_size))) {
		return;
	}
	float depth = texelFetch(source_depth, pos, 0).r;
	if (depth <= 0.0) {
		return; // Sky (reversed z).
	}
	uint level_count = uint(header[3].x);
	if (level_count == 0u) {
		return;
	}

	vec2 uv = (vec2(pos) + 0.5) / vec2(params.screen_size);
	vec4 unprojected = params.inv_projection * vec4(uv * 2.0 - 1.0, depth, 1.0);
	vec3 vertex = unprojected.xyz / unprojected.w;

	float level_scale = header[3].y;
	float level_float = floor(log2(max(-vertex.z, 0.0001)) + level_scale + 0.5);
	uint level = uint(clamp(level_float, 0.0, float(level_count - 1u)));

	vec2 ls = vec2(dot(header[0].xyz, vertex) + header[0].w, dot(header[1].xyz, vertex) + header[1].w);
	ivec2 page = ivec2(floor(ls / header[5u + level].z));
	uvec2 wrapped = uvec2(page) & uvec2(63u);
	uint index = wrapped.y * 64u + wrapped.x;
	atomicOr(marks[level * 128u + (index >> 5u)], 1u << (index & 31u));
}
