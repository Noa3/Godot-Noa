#[compute]
#version 450

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

#include "res://addons/fluid_kit/shaders/fluid_common.glslinc"

layout(set = 0, binding = 1, std430) restrict buffer PosBuffer {
	vec4 pos[];
};
layout(set = 0, binding = 3, std430) restrict readonly buffer PredBuffer {
	vec4 pred[];
};
layout(set = 0, binding = 6, std430) restrict writeonly buffer VtmpBuffer {
	vec4 vtmp[];
};

void main() {
	uint i = gl_GlobalInvocationID.x;
	if (i >= uint(P.i0.x)) {
		return;
	}
	vec4 p = pos[i];
	if (p.w < 0.5) {
		vtmp[i] = vec4(0.0);
		return;
	}
	vec4 q = pred[i];
	if (q.w < 0.5) {
		pos[i] = vec4(q.xyz, 0.0);
		vtmp[i] = vec4(0.0);
		return;
	}
	vec3 v = (q.xyz - p.xyz) / P.bmin_dt.w;
	float sp = length(v);
	if (sp > P.grav_vmax.w) {
		v *= P.grav_vmax.w / sp;
	}
	pos[i] = vec4(q.xyz, 1.0);
	vtmp[i] = vec4(v, 0.0);
}
