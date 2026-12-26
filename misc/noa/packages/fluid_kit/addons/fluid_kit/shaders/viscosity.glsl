#[compute]
#version 450

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

#include "res://addons/fluid_kit/shaders/fluid_common.glslinc"

layout(set = 0, binding = 1, std430) restrict readonly buffer PosBuffer {
	vec4 pos[];
};
layout(set = 0, binding = 2, std430) restrict writeonly buffer VelBuffer {
	vec4 vel[];
};
layout(set = 0, binding = 6, std430) restrict readonly buffer VtmpBuffer {
	vec4 vtmp[];
};
layout(set = 0, binding = 7, std430) restrict readonly buffer CountBuffer {
	uint counts[];
};
layout(set = 0, binding = 8, std430) restrict readonly buffer ItemBuffer {
	uint items[];
};

void main() {
	uint i = gl_GlobalInvocationID.x;
	if (i >= uint(P.i0.x)) {
		return;
	}
	vec4 pi4 = pos[i];
	vec3 v = vtmp[i].xyz;
	if (pi4.w < 0.5) {
		vel[i] = vec4(0.0);
		return;
	}
	vec3 pi = pi4.xyz;
	float h = kernel_h();
	float h2 = h * h;
	float m = P.f0.y;
	float rho0 = P.f0.x;
	ivec3 c = cell_of(pi);
	vec3 visc = vec3(0.0);
	vec3 coh = vec3(0.0);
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
					if (j == i) {
						continue;
					}
					vec4 pj4 = pos[j];
					if (pj4.w < 0.5) {
						continue;
					}
					vec3 r = pi - pj4.xyz;
					float r2 = dot(r, r);
					if (r2 >= h2 || r2 < 1e-12) {
						continue;
					}
					float rr = sqrt(r2);
					// XSPH viscosity: move towards the weighted mean velocity of the neighbors.
					visc += (vtmp[j].xyz - v) * (m / rho0 * poly6(r2));
					// Cohesion: neighbors pull, strongest at about half the kernel radius.
					float s = rr / h;
					coh -= (r / rr) * (4.0 * s * (1.0 - s));
				}
			}
		}
	}
	float dt = P.bmin_dt.w;
	v += visc * P.f1.y;
	v += coh * (P.f1.z / max(P.f3.w, 1.0)) * dt;
	v /= 1.0 + P.f1.w * dt;
	if (P.i0.z == 2) {
		v.z = 0.0;
	}
	vel[i] = vec4(v, 0.0);
}
