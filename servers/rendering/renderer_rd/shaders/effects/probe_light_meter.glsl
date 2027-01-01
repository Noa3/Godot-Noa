#[compute]

#version 450

#VERSION_DEFINES

// Godot-Noa: measures the ambient light of the surroundings of a reflection probe.
// While a probe is captured, the scene shader writes the luminance of the ambient light of each surface it shades into the alpha
// channel (encoded, see ALPHA_* below). This pass averages that alpha over all six faces of the cubemap, weighted by solid angle,
// and stores the result for the atlas layer of the probe. Pixels that hold no surface (sky, background: alpha 1 or 0) are left out.

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform samplerCube source_cube;

layout(set = 0, binding = 1, std430) restrict buffer Meter {
	float values[];
}
meter;

layout(push_constant, std430) uniform Params {
	uint layer;
	uint grid; // samples per face edge
	uint layer_count;
	uint pad;
}
params;

// The encoding of the scene shader: alpha = ALPHA_BIAS + luminance * ALPHA_SCALE, for luminance 0 to 2.
#define ALPHA_BIAS 0.005
#define ALPHA_SCALE 0.49

shared float sum_value[64];
shared float sum_weight[64];

vec3 face_direction(uint p_face, float p_u, float p_v) {
	switch (p_face) {
		case 0:
			return vec3(1.0, -p_v, -p_u);
		case 1:
			return vec3(-1.0, -p_v, p_u);
		case 2:
			return vec3(p_u, 1.0, p_v);
		case 3:
			return vec3(p_u, -1.0, -p_v);
		case 4:
			return vec3(p_u, -p_v, 1.0);
		default:
			return vec3(-p_u, -p_v, -1.0);
	}
}

void main() {
	uint per_face = params.grid * params.grid;
	uint total = per_face * 6u;

	float value = 0.0;
	float weight = 0.0;
	for (uint i = gl_LocalInvocationIndex; i < total; i += 64u) {
		uint face = i / per_face;
		uint rest = i - face * per_face;
		uint y = rest / params.grid;
		uint x = rest - y * params.grid;
		float u = (float(x) + 0.5) / float(params.grid) * 2.0 - 1.0;
		float v = (float(y) + 0.5) / float(params.grid) * 2.0 - 1.0;
		float a = textureLod(source_cube, face_direction(face, u, v), 0.0).a;
		if (a > 0.004 && a < 0.99) {
			float solid_angle = pow(1.0 + u * u + v * v, -1.5);
			value += max((a - ALPHA_BIAS) / ALPHA_SCALE, 0.0) * solid_angle;
			weight += solid_angle;
		}
	}
	sum_value[gl_LocalInvocationIndex] = value;
	sum_weight[gl_LocalInvocationIndex] = weight;
	barrier();

	for (uint s = 32u; s > 0u; s >>= 1u) {
		if (gl_LocalInvocationIndex < s) {
			sum_value[gl_LocalInvocationIndex] += sum_value[gl_LocalInvocationIndex + s];
			sum_weight[gl_LocalInvocationIndex] += sum_weight[gl_LocalInvocationIndex + s];
		}
		barrier();
	}

	if (gl_LocalInvocationIndex == 0u && params.layer < params.layer_count) {
		// 0 means "no measurement": nothing but sky in view, or the scene shader did not write the value.
		meter.values[params.layer] = sum_weight[0] > 0.0 ? sum_value[0] / sum_weight[0] : 0.0;
	}
}
