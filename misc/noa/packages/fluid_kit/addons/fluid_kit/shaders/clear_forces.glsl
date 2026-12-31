#[compute]
#version 450

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

#include "res://addons/fluid_kit/shaders/fluid_common.glslinc"

layout(set = 0, binding = 10, std430) restrict writeonly buffer ForceBuffer {
	int forces[];
};

void main() {
	uint i = gl_GlobalInvocationID.x;
	if (i < uint(P.i0.y) * 8u) {
		forces[i] = 0;
	}
}
