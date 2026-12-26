#[compute]
#version 450

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

#include "res://addons/fluid_kit/shaders/fluid_common.glslinc"

layout(set = 0, binding = 3, std430) restrict readonly buffer PredBuffer {
	vec4 pred[];
};
layout(set = 0, binding = 4, std430) restrict writeonly buffer DeltaBuffer {
	vec4 dpos[];
};
layout(set = 0, binding = 5, std430) restrict readonly buffer LambdaBuffer {
	float lambda[];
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
	vec4 pi4 = pred[i];
	if (pi4.w < 0.5) {
		dpos[i] = vec4(0.0);
		return;
	}
	vec3 pi = pi4.xyz;
	float h2 = kernel_h() * kernel_h();
	float m = P.f0.y;
	float rho0 = P.f0.x;
	float li = lambda[i];
	ivec3 c = cell_of(pi);
	vec3 dp = vec3(0.0);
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
					vec4 pj4 = pred[j];
					if (pj4.w < 0.5) {
						continue;
					}
					vec3 r = pi - pj4.xyz;
					float r2 = dot(r, r);
					if (r2 >= h2) {
						continue;
					}
					float rr = sqrt(r2);
					// Artificial pressure against clumping (tensile instability).
					float ratio = poly6(r2) / P.f1.x;
					float scorr = -P.f0.w * ratio * ratio * ratio * ratio;
					dp += (li + lambda[j] + scorr) * spiky_grad(r, rr);
				}
			}
		}
	}
	dp *= m / rho0 * P.f3.z;
	float lim = P.f2.w;
	float len = length(dp);
	if (len > lim) {
		dp *= lim / len;
	}
	if (P.i0.z == 2) {
		dp.z = 0.0;
	}
	dpos[i] = vec4(dp, 0.0);
}
