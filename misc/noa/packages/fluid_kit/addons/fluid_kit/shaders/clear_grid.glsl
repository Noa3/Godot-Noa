#[compute]
#version 450

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

#include "res://addons/fluid_kit/shaders/fluid_common.glslinc"

layout(set = 0, binding = 7, std430) restrict writeonly buffer CountBuffer {
	uint counts[];
};

void main() {
	uint i = gl_GlobalInvocationID.x;
	uint total = uint(P.grid_dim_cap.x * P.grid_dim_cap.y * P.grid_dim_cap.z);
	if (i < total) {
		counts[i] = 0u;
	}
}
