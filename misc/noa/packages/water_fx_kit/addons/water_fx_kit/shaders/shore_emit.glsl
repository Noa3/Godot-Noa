#[compute]
#version 450

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

#include "res://addons/water_fx_kit/shaders/shore_common.glslinc"

// Two vec4 per site: (position, 0) and (normal, 0).
layout(set = 0, binding = 1, std430) restrict readonly buffer SiteBuffer {
	vec4 sites[];
};
layout(set = 0, binding = 2, std430) restrict buffer AccBuffer {
	float acc[];
};
layout(set = 0, binding = 3, std430) restrict buffer CounterBuffer {
	uint counter[4];
};
layout(set = 0, binding = 4, std430) restrict writeonly buffer PosBuffer {
	vec4 pos[]; // xyz, life left (0 = free)
};
layout(set = 0, binding = 5, std430) restrict writeonly buffer VelBuffer {
	vec4 vel[]; // xyz, kind
};

void spawn(vec3 p, vec3 v, float kind, float life) {
	uint slot = atomicAdd(counter[0], 1u) % uint(P[8].y + 0.5);
	pos[slot] = vec4(p, life);
	vel[slot] = vec4(v, kind);
}

// Where water meets the ground, the moving surface hits it: the speed with which the water runs into the ground
// decides how much spray, foam and air goes up. Nothing is emitted where the surface is far from the site.
void main() {
	uint i = gl_GlobalInvocationID.x;
	if (i >= uint(P[8].x + 0.5)) {
		return;
	}
	vec3 s = sites[i * 2u].xyz;
	vec3 n = sites[i * 2u + 1u].xyz;
	vec3 wv;
	float h = surface_at(s.xz, wv);
	float rel = s.y - h;
	float band = P[10].x;
	if (abs(rel) > band) {
		return;
	}
	// The water pushed into the face, plus the run-up: where waves meet a wall they are reflected, and the surface at
	// the wall rises about twice as fast as the open water does.
	float impact = max(-dot(wv, n), 0.0) + 0.8 * max(wv.y, 0.0) * (1.0 - max(n.y, 0.0));
	float closeness = 1.0 - abs(rel) / band;
	float rate = impact * impact * P[10].y * closeness;
	acc[i] += rate * P[8].w;
	int count = int(min(floor(acc[i]), 3.0));
	acc[i] -= float(count);
	acc[i] = min(acc[i], 1.0);
	uint rng = hash_u(i * 9781u + uint(P[10].z) * 6271u + 17u);
	vec3 up = vec3(0.0, 1.0, 0.0);
	vec3 t1 = normalize(cross(n, up) + vec3(1e-4, 0.0, 0.0));
	vec3 t2 = cross(n, t1);
	for (int c = 0; c < count; c++) {
		float r1 = rand01(rng) - 0.5;
		float r2 = rand01(rng) - 0.5;
		float r3 = rand01(rng);
		float push = P[9].z * impact;
		// Spray leaves the surface of the ground sideways and up, more for harder hits.
		vec3 v = n * (0.4 + push * (0.25 + 0.25 * r3)) + up * (0.8 + push * (0.35 + 0.35 * r3)) + (t1 * r1 + t2 * r2) * (0.6 + push * 0.5);
		spawn(s + n * 0.04, v, KIND_SPRAY, SPRAY_LIFE * (0.7 + 0.5 * r3));
		// Every second drop also leaves a patch of foam on the water next to the site.
		if (r3 > 0.45) {
			vec3 fp = vec3(s.x, h, s.z) + n * (0.15 + 0.5 * r3) + t1 * (r1 * 0.8);
			spawn(fp, wv * 0.5 + n * 0.15, KIND_FOAM, P[9].w * (0.6 + 0.8 * r2 + 0.4));
		}
		// And air goes down into the water where the wave breaks.
		if (r3 < 0.35 && impact > 0.25) {
			vec3 bp = vec3(s.x, h - 0.1 - 0.3 * r1, s.z) + n * 0.1;
			spawn(bp, vec3(r1 * 0.2, 0.0, r2 * 0.2), KIND_BUBBLE, BUBBLE_LIFE * (0.6 + 0.6 * r2 + 0.3));
		}
	}
}
