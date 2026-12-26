#[compute]
#version 450

layout(local_size_x = 4, local_size_y = 4, local_size_z = 4) in;

#include "res://addons/fluid_kit/shaders/fluid_common.glslinc"

layout(set = 0, binding = 1, std430) restrict readonly buffer PosBuffer {
	vec4 pos[];
};
layout(set = 0, binding = 2, std430) restrict readonly buffer VelBuffer {
	vec4 vel[];
};
layout(set = 0, binding = 7, std430) restrict readonly buffer CountBuffer {
	uint counts[];
};
layout(set = 0, binding = 8, std430) restrict readonly buffer ItemBuffer {
	uint items[];
};
layout(set = 0, binding = 11, rg16f) uniform restrict writeonly image3D field;

// Smooth density of the particles on a regular grid: the surface is drawn where it crosses 0.5.
// Red = density (1 inside the liquid), green = how fast the liquid moves there (for foam).
void main() {
	ivec3 v = ivec3(gl_GlobalInvocationID.xyz);
	if (any(greaterThanEqual(v, P.i1.xyz))) {
		return;
	}
	vec3 wp = P.f5.xyz + (vec3(v) + 0.5) * P.f4.x;
	float R = P.f4.y;
	float R2 = R * R;
	ivec3 c = cell_of(wp);
	float sum = 0.0;
	float speed = 0.0;
	for (int dz = -1; dz <= 1; dz++) {
		for (int dy = -1; dy <= 1; dy++) {
			for (int dx = -1; dx <= 1; dx++) {
				ivec3 cc = c + ivec3(dx, dy, dz);
				if (!cell_valid(cc)) {
					continue;
				}
				uint cid = cell_id(cc);
				uint cnt = min(counts[cid], uint(CAP));
				for (uint k = 0u; k < cnt; k++) {
					uint j = items[cid * uint(CAP) + k];
					vec3 r = wp - pos[j].xyz;
					float r2 = dot(r, r);
					if (r2 >= R2) {
						continue;
					}
					float w = 1.0 - r2 / R2;
					w = w * w * w;
					sum += w;
					speed += w * length(vel[j].xyz);
				}
			}
		}
	}
	imageStore(field, v, vec4(sum * P.f4.z, speed / max(sum, 1e-4), 0.0, 0.0));
}
