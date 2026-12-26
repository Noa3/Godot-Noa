#[compute]
#version 450

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

#include "res://addons/fluid_kit/shaders/fluid_common.glslinc"

layout(set = 0, binding = 1, std430) restrict readonly buffer PosBuffer {
	vec4 pos[];
};
layout(set = 0, binding = 2, std430) restrict readonly buffer VelBuffer {
	vec4 vel[];
};
layout(set = 0, binding = 12, rgba32f) uniform restrict writeonly image2D pos_image;

// Writes the particles into a texture (256 per row) so that the particle and 2D drawing can read them.
void main() {
	uint i = gl_GlobalInvocationID.x;
	if (i >= uint(P.i0.x)) {
		return;
	}
	vec4 p = pos[i];
	imageStore(pos_image, ivec2(int(i & 255u), int(i >> 8u)), vec4(p.xyz, p.w * (0.5 + 0.5 * min(length(vel[i].xyz) / max(P.grav_vmax.w, 1e-3) * 4.0, 1.0))));
}
