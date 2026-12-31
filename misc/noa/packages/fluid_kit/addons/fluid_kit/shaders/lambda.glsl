#[compute]
#version 450

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

#include "res://addons/fluid_kit/shaders/fluid_common.glslinc"

layout(set = 0, binding = 3, std430) restrict readonly buffer PredBuffer {
	vec4 pred[];
};
layout(set = 0, binding = 5, std430) restrict writeonly buffer LambdaBuffer {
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
		lambda[i] = 0.0;
		return;
	}
	vec3 pi = pi4.xyz;
	float h2 = kernel_h() * kernel_h();
	float m = P.f0.y;
	float rho0 = P.f0.x;
	ivec3 c = cell_of(pi);
	float rho = 0.0;
	vec3 grad_i = vec3(0.0);
	float sum_g2 = 0.0;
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
					vec4 pj4 = pred[j];
					if (pj4.w < 0.5) {
						continue;
					}
					vec3 r = pi - pj4.xyz;
					float r2 = dot(r, r);
					if (r2 >= h2) {
						continue;
					}
					rho += m * poly6(r2);
					if (j != i) {
						vec3 g = (m / rho0) * spiky_grad(r, sqrt(r2));
						grad_i += g;
						sum_g2 += dot(g, g);
					}
				}
			}
		}
	}
	sum_g2 += dot(grad_i, grad_i);
	float cons = rho / rho0 - 1.0;
	// Only compression is corrected: the fluid is free to come apart at the surface.
	cons = max(cons, 0.0);
	lambda[i] = -cons / (sum_g2 + P.f0.z);
}
