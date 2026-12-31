#[compute]
#version 450

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

#include "res://addons/water_fx_kit/shaders/caustics_common.glslinc"

layout(set = 0, binding = 1, std430) restrict writeonly buffer WavyBuffer {
	uint wavy[];
};
layout(set = 0, binding = 2, std430) restrict writeonly buffer FlatBuffer {
	uint flat_sum[];
};

void main() {
	uint i = gl_GlobalInvocationID.x;
	int n = cells_per_side();
	if (i < uint(n * n)) {
		wavy[i] = 0u;
		flat_sum[i] = 0u;
	}
}
