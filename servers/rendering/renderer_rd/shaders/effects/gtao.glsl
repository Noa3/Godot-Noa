// Godot-Noa: ground truth ambient occlusion (GTAO), selectable next to SSAO (ASSAO).
//
// Written from the paper "Practical Realtime Strategies for Accurate Indirect Occlusion", Jorge Jimenez, Xian-Chun Wu,
// Angelo Pesce and Adrian Jarabo, SIGGRAPH 2016 (cosine weighted visibility integrated per slice, analytic arc integral).
// The thin-occluder falloff and the sample distribution follow the ideas of the paper and its public follow ups.
// No code of another implementation is used.

#[compute]

#version 450

#VERSION_DEFINES

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

// This push_constant is exactly 128 bytes.
layout(push_constant, std430) uniform Params {
	ivec2 screen_size; // 8
	vec2 pixel_size; // 16

	vec2 NDC_to_view_mul; // 24
	vec2 NDC_to_view_add; // 32

	float depth_linearize_mul; // 36
	float depth_linearize_add; // 40
	float z_near; // 44, orthogonal only
	float z_far; // 48, orthogonal only

	float radius; // 52, view space
	float falloff_range; // 56, fraction of the radius over which occluders fade out
	float pad_a; // 60
	float max_pixel_radius; // 64

	float intensity; // 68
	float power; // 72
	float sharpness; // 76
	float fade_out_mul; // 80

	float fade_out_add; // 84
	int slices; // 88
	int steps; // 92
	int is_orthogonal; // 96

	int denoise_radius; // 100
	float pad0; // 104
	float pad1; // 108
	float pad2; // 112
	vec4 pad3; // 128
}
params;

layout(set = 0, binding = 0) uniform sampler2D source_depth;
layout(rgba8, set = 0, binding = 1) uniform restrict readonly image2D source_normal;

#if defined(MODE_MAIN)
layout(r8, set = 1, binding = 0) uniform restrict writeonly image2D dest_image;
#else
layout(set = 1, binding = 0) uniform sampler2D source_ao;
layout(r8, set = 1, binding = 1) uniform restrict writeonly image2D dest_image;
#endif

const float PI = 3.14159265359;
const float HALF_PI = 1.57079632679;

// Positive distance along the view direction. Returns a negative value for the sky.
float load_view_depth(ivec2 p_pos) {
	float raw = texelFetch(source_depth, p_pos, 0).r;
	if (params.is_orthogonal != 0) {
		float depth = raw * 2.0 - 1.0;
		return -(depth * (params.z_far - params.z_near) - (params.z_far + params.z_near)) / 2.0;
	}
	if (raw <= 0.0) {
		return -1.0; // Reverse Z: the far plane is the sky.
	}
	return params.depth_linearize_mul / (params.depth_linearize_add - raw);
}

vec3 view_position(vec2 p_uv, float p_depth) {
	vec2 xy = params.NDC_to_view_mul * p_uv + params.NDC_to_view_add;
	if (params.is_orthogonal != 0) {
		return vec3(xy, p_depth);
	}
	return vec3(xy * p_depth, p_depth);
}

vec3 load_normal(ivec2 p_pos) {
	vec3 n = normalize(imageLoad(source_normal, p_pos).xyz * 2.0 - 1.0);
	n.z = -n.z;
	return n;
}

// Four by four dither, so that the denoise below can average the pattern away.
float bayer4(ivec2 p) {
	const float m[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
	return (m[(p.y & 3) * 4 + (p.x & 3)] + 0.5) / 16.0;
}

float fast_acos(float p_x) {
	// Maximum error about 7e-5 rad (Abramowitz and Stegun 4.4.45), good enough for the arc integral.
	float x = abs(p_x);
	float res = -0.0187293;
	res = res * x + 0.0742610;
	res = res * x - 0.2121144;
	res = res * x + 1.5707288;
	res *= sqrt(max(0.0, 1.0 - x));
	return p_x >= 0.0 ? res : PI - res;
}

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pos, params.screen_size))) {
		return;
	}

#if defined(MODE_MAIN)
	float center_depth = load_view_depth(pos);
	if (center_depth <= 0.0) {
		imageStore(dest_image, pos, vec4(1.0));
		return;
	}

	vec2 uv = (vec2(pos) + 0.5) * params.pixel_size;
	vec3 P = view_position(uv, center_depth);
	vec3 V = params.is_orthogonal != 0 ? vec3(0.0, 0.0, -1.0) : -normalize(P);
	vec3 N = load_normal(pos);

	// Effect radius in pixels.
	float view_pixel_size = params.NDC_to_view_mul.x * params.pixel_size.x * (params.is_orthogonal != 0 ? 1.0 : center_depth);
	float radius_px = min(params.radius / view_pixel_size, params.max_pixel_radius);
	if (radius_px < 1.5) {
		imageStore(dest_image, pos, vec4(1.0));
		return;
	}
	// The radius that fits on the screen, and the range over which far occluders fade out (full weight up to radius - range).
	float radius_view = radius_px * view_pixel_size;
	float falloff_range = max(params.falloff_range, 0.01) * radius_view;
	float falloff_mul = -1.0 / falloff_range;
	float falloff_add = (radius_view - falloff_range) / falloff_range + 1.0;

	float noise_slice = bayer4(pos);
	float noise_step = bayer4(pos + ivec2(2, 1) + ivec2(pos.y & 1, pos.x & 1));

	float visibility = 0.0;
	for (int slice = 0; slice < params.slices; slice++) {
		float phi = (float(slice) + noise_slice) / float(params.slices) * PI;
		vec2 omega = vec2(cos(phi), -sin(phi)); // Screen space, y points down.

		vec3 direction = vec3(cos(phi), sin(phi), 0.0);
		vec3 ortho_direction = direction - dot(direction, V) * V;
		vec3 axis = normalize(cross(ortho_direction, V));
		vec3 projected_normal = N - axis * dot(N, axis);
		float projected_length = length(projected_normal);
		if (projected_length < 0.0001) {
			visibility += 1.0;
			continue;
		}

		float sign_norm = sign(dot(ortho_direction, projected_normal));
		float cos_norm = clamp(dot(projected_normal, V) / projected_length, 0.0, 1.0);
		float n = sign_norm * fast_acos(cos_norm);

		float low_horizon_cos0 = cos(n + HALF_PI);
		float low_horizon_cos1 = cos(n - HALF_PI);
		float horizon_cos0 = low_horizon_cos0;
		float horizon_cos1 = low_horizon_cos1;

		for (int step_index = 0; step_index < params.steps; step_index++) {
			float s = (float(step_index) + noise_step) / float(params.steps);
			s = s * s; // More samples close to the pixel.
			s = max(s * radius_px, float(step_index) + 1.0); // Never sample the pixel itself or the same pixel twice.
			vec2 offset = omega * s;

			ivec2 pos0 = ivec2(vec2(pos) + offset + 0.5);
			ivec2 pos1 = ivec2(vec2(pos) - offset + 0.5);

			if (all(greaterThanEqual(pos0, ivec2(0))) && all(lessThan(pos0, params.screen_size))) {
				float d0 = load_view_depth(pos0);
				if (d0 > 0.0) {
					vec3 delta = view_position((vec2(pos0) + 0.5) * params.pixel_size, d0) - P;
					float dist = length(delta);
					float shc = dot(delta, V) / max(dist, 0.00001);
					float weight = clamp(dist * falloff_mul + falloff_add, 0.0, 1.0);
					shc = mix(low_horizon_cos0, shc, weight);
					horizon_cos0 = max(horizon_cos0, shc);
				}
			}
			if (all(greaterThanEqual(pos1, ivec2(0))) && all(lessThan(pos1, params.screen_size))) {
				float d1 = load_view_depth(pos1);
				if (d1 > 0.0) {
					vec3 delta = view_position((vec2(pos1) + 0.5) * params.pixel_size, d1) - P;
					float dist = length(delta);
					float shc = dot(delta, V) / max(dist, 0.00001);
					float weight = clamp(dist * falloff_mul + falloff_add, 0.0, 1.0);
					shc = mix(low_horizon_cos1, shc, weight);
					horizon_cos1 = max(horizon_cos1, shc);
				}
			}
		}

		float h0 = -fast_acos(horizon_cos1);
		float h1 = fast_acos(horizon_cos0);
		h0 = n + clamp(h0 - n, -HALF_PI, HALF_PI);
		h1 = n + clamp(h1 - n, -HALF_PI, HALF_PI);

		float sin_n = sin(n);
		float iarc0 = (cos_norm + 2.0 * h0 * sin_n - cos(2.0 * h0 - n)) * 0.25;
		float iarc1 = (cos_norm + 2.0 * h1 * sin_n - cos(2.0 * h1 - n)) * 0.25;
		visibility += projected_length * (iarc0 + iarc1);
	}
	visibility = clamp(visibility / float(params.slices), 0.0, 1.0);

	// intensity 2.0 (the default) is the visibility as it is. Power darkens or lightens the result.
	float occlusion = clamp((1.0 - visibility) * params.intensity * 0.5, 0.0, 1.0);
	float ao = pow(1.0 - occlusion, params.power);

	// Fade out with distance.
	float fade = clamp(center_depth * params.fade_out_mul + params.fade_out_add, 0.0, 1.0);
	ao = mix(1.0, ao, fade);
	imageStore(dest_image, pos, vec4(ao));

#else // Denoise: one dimensional, depth and plane aware blur. Run once along x and once along y.

	float center_depth = load_view_depth(pos);
	if (center_depth <= 0.0) {
		imageStore(dest_image, pos, vec4(1.0));
		return;
	}
	vec2 uv = (vec2(pos) + 0.5) * params.pixel_size;
	vec3 P = view_position(uv, center_depth);
	vec3 N = load_normal(pos);

#if defined(MODE_DENOISE_X)
	const ivec2 axis = ivec2(1, 0);
#else
	const ivec2 axis = ivec2(0, 1);
#endif

	float tolerance = center_depth * mix(0.06, 0.008, params.sharpness);
	float sum = texelFetch(source_ao, pos, 0).r;
	float sum_weight = 1.0;
	for (int i = 1; i <= params.denoise_radius; i++) {
		for (int side = -1; side <= 1; side += 2) {
			ivec2 q = pos + axis * (i * side);
			if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, params.screen_size))) {
				continue;
			}
			float d = load_view_depth(q);
			if (d <= 0.0) {
				continue;
			}
			vec3 Q = view_position((vec2(q) + 0.5) * params.pixel_size, d);
			float plane_distance = abs(dot(N, Q - P));
			float w = clamp(1.0 - plane_distance / tolerance, 0.0, 1.0);
			w *= 1.0 - float(i) / float(params.denoise_radius + 1) * 0.5; // A little lower weight further away.
			sum += texelFetch(source_ao, q, 0).r * w;
			sum_weight += w;
		}
	}
	imageStore(dest_image, pos, vec4(sum / sum_weight));
#endif
}
