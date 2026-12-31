#[compute]
#version 450

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

#include "res://addons/water_fx_kit/shaders/caustics_common.glslinc"

layout(set = 0, binding = 1, std430) restrict readonly buffer WavyBuffer {
	uint wavy[];
};
layout(set = 0, binding = 2, std430) restrict readonly buffer FlatBuffer {
	uint flat_sum[];
};
layout(set = 0, binding = 4, r16f) uniform restrict writeonly image2D result;

void main() {
	ivec2 c = ivec2(gl_GlobalInvocationID.xy);
	int n = cells_per_side();
	if (c.x >= n || c.y >= n) {
		return;
	}
	uint idx = uint(c.y * n + c.x);
	float a = float(wavy[idx]) / FIXED;
	float b = float(flat_sum[idx]) / FIXED;
	// Light of the wavy surface relative to flat water. Cells that no flat beam reached have no reference.
	float ratio = b > 0.05 ? min(a / b, P[12].z) : 0.0;

	// Light beyond what flat water would give; the lighting of the scene already provides the rest.
	float extra = max(ratio - P[13].w, 0.0) * P[12].w;

	// Fade out towards the window edge so the effect has no visible border.
	vec2 e = (vec2(c) + 0.5) / float(n);
	float edge = smoothstep(0.0, 0.18, min(min(e.x, 1.0 - e.x), min(e.y, 1.0 - e.y)));

	imageStore(result, c, vec4(extra * edge, 0.0, 0.0, 0.0));
}
