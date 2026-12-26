#[compute]
#version 450

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

#include "res://addons/fluid_kit/shaders/fluid_common.glslinc"

layout(set = 0, binding = 3, std430) restrict readonly buffer SourceBuffer {
	vec4 src[];
};
layout(set = 0, binding = 7, std430) restrict buffer CountBuffer {
	uint counts[];
};
layout(set = 0, binding = 8, std430) restrict writeonly buffer ItemBuffer {
	uint items[];
};

void main() {
	uint i = gl_GlobalInvocationID.x;
	if (i >= uint(P.i0.x)) {
		return;
	}
	vec4 p = src[i];
	if (p.w < 0.5) {
		return;
	}
	uint cid = cell_id(cell_of(p.xyz));
	uint slot = atomicAdd(counts[cid], 1u);
	if (slot < uint(CAP)) {
		items[cid * uint(CAP) + slot] = i;
	}
}
