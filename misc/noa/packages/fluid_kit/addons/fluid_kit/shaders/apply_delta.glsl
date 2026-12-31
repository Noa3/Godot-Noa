#[compute]
#version 450

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

#include "res://addons/fluid_kit/shaders/fluid_common.glslinc"

layout(set = 0, binding = 1, std430) restrict buffer PosBuffer {
	vec4 pos[];
};
layout(set = 0, binding = 3, std430) restrict buffer PredBuffer {
	vec4 pred[];
};
layout(set = 0, binding = 4, std430) restrict readonly buffer DeltaBuffer {
	vec4 dpos[];
};
layout(set = 0, binding = 9, std430) restrict readonly buffer ColliderBuffer {
	vec4 colliders[];
};
layout(set = 0, binding = 10, std430) restrict buffer ForceBuffer {
	int forces[];
};

#include "res://addons/fluid_kit/shaders/fluid_colliders.glslinc"

void main() {
	uint i = gl_GlobalInvocationID.x;
	if (i >= uint(P.i0.x)) {
		return;
	}
	vec4 q4 = pred[i];
	if (q4.w < 0.5) {
		return;
	}
	vec3 p = q4.xyz + dpos[i].xyz;
	vec3 old = pos[i].xyz;
	float dt = P.bmin_dt.w;
	float rad = P.f2.y;
	bool dead = false;
	for (uint k = 0u; k < uint(P.i0.y); k++) {
		float d = collider_sdf(k, p);
		bool inverted = (int(colliders[k * 8u].y) & 1) != 0;
		bool drain = (int(colliders[k * 8u].y) & 2) != 0;
		if (inverted) {
			d = -d;
		}
		if (drain) {
			// A drain removes the particle once its center is inside (inverted: once it is outside).
			if (d < 0.0) {
				dead = true;
			}
			continue;
		}
		d -= rad;
		if (d < 0.0) {
			vec3 n = collider_normal(k, p);
			vec3 corr = -n * d;
			p += corr;
			// Wall friction: slow the motion along the surface relative to the collider.
			vec3 vcol = collider_velocity_at(k, p);
			vec3 rel = (p - old) - vcol * dt;
			vec3 tang = rel - n * dot(rel, n);
			vec3 fr = tang * P.f2.z;
			p -= fr;
			// The particle was pushed by corr + fr away from the collider: the collider feels the opposite impulse.
			vec3 imp = -P.f0.y * (corr - fr) / dt * P.f4.w;
			vec3 arm = p - colliders[k * 8u + 1u].xyz;
			vec3 tq = cross(arm, imp);
			uint fb = k * 8u;
			atomicAdd(forces[fb + 0u], int(imp.x));
			atomicAdd(forces[fb + 1u], int(imp.y));
			atomicAdd(forces[fb + 2u], int(imp.z));
			atomicAdd(forces[fb + 3u], int(tq.x));
			atomicAdd(forces[fb + 4u], int(tq.y));
			atomicAdd(forces[fb + 5u], int(tq.z));
		}
	}
	// The domain box.
	float margin = rad;
	vec3 lo = P.bmin_dt.xyz + vec3(margin);
	vec3 hi = P.bmax_h.xyz - vec3(margin);
	if (P.i0.z == 2) {
		lo.z = P.bmin_dt.z;
		hi.z = P.bmin_dt.z;
	}
	if ((P.i0.w & 1) != 0 && p.y < P.bmin_dt.y) {
		dead = true;
	}
	if ((P.i0.w & 1) != 0) {
		lo.y = -1e30;
	}
	p = clamp(p, lo, hi);
	if (dead) {
		pred[i] = vec4(p, 0.0);
	} else {
		pred[i] = vec4(p, 1.0);
	}
}
