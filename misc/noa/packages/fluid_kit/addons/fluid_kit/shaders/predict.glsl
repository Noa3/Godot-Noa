#[compute]
#version 450

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

#include "res://addons/fluid_kit/shaders/fluid_common.glslinc"

layout(set = 0, binding = 1, std430) restrict readonly buffer PosBuffer {
	vec4 pos[];
};
layout(set = 0, binding = 2, std430) restrict buffer VelBuffer {
	vec4 vel[];
};
layout(set = 0, binding = 3, std430) restrict writeonly buffer PredBuffer {
	vec4 pred[];
};

void main() {
	uint i = gl_GlobalInvocationID.x;
	if (i >= uint(P.i0.x)) {
		return;
	}
	vec4 p = pos[i];
	if (p.w < 0.5) {
		pred[i] = vec4(p.xyz, 0.0);
		return;
	}
	float dt = P.bmin_dt.w;
	vec3 v = vel[i].xyz + P.grav_vmax.xyz * dt;
	float sp = length(v);
	if (sp > P.grav_vmax.w) {
		v *= P.grav_vmax.w / sp;
	}
	if (P.i0.z == 2) {
		v.z = 0.0;
	}
	vel[i] = vec4(v, 0.0);
	pred[i] = vec4(p.xyz + v * dt, 1.0);
}
