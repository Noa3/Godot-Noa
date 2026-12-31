#[compute]

#version 460

#VERSION_DEFINES

// Hybrid ray tracing, shadows (RAYTRACING_MODE_HYBRID). Two passes over the rasterizer's depth and normal_roughness:
//   MODE_TRACE:   per pixel and per selected light one shadow ray towards a random point of the light's disc or sphere
//                 (cone around the sun direction), so the penumbra comes out of the light's size.
//   MODE_RESOLVE: small bilateral filter, temporal accumulation with reprojection and neighbourhood clamp, and the write
//                 into the visibility texture the forward shader reads (RGBA8, one channel per ray-traced light).
// See docs/godot-noa/HYBRID_RAYTRACING.md.

#ifdef MODE_TRACE
#extension GL_EXT_control_flow_attributes : enable
#extension GL_EXT_ray_query : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference2 : require
#extension GL_ARB_gpu_shader_int64 : require
#extension GL_EXT_nonuniform_qualifier : require
#endif

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

#ifdef MODE_TRACE

#include "raytracing_inc.glsl"

#include "raytracing_hit_inc.glsl"

layout(set = 1, binding = 0) uniform accelerationStructureEXT tlas;

layout(set = 1, binding = 1, std430) readonly buffer GeometryBuffer {
	GeometryData geometries[];
};

layout(set = 1, binding = 2, std430) readonly buffer MaterialBuffer {
	MaterialData materials[];
};

#include "raytracing_entry_material_inc.glsl"

layout(set = 1, binding = 3) uniform sampler SAMPLER_LINEAR_WITH_MIPMAPS_REPEAT;

layout(set = 2, binding = 0) uniform texture2D bindless_textures[];

#include "raytracing_shadow_query_inc.glsl"

#endif // MODE_TRACE

layout(set = 0, binding = 0) uniform sampler2D source_depth;
layout(set = 0, binding = 1) uniform sampler2D source_normal_roughness;

#define MAX_LIGHTS 4

layout(set = 0, binding = 5, std140) uniform HybridShadowParams {
	mat4 inv_projection; // clip (with depth correction) to view
	mat4 view_to_world;
	mat4 prev_world_to_clip; // previous frame, same depth correction
	// Per light, two vec4: [0] xyz world direction towards the light (directional) or world position, w 0 = directional, 1 = positional;
	// [1] x tangent of the angular radius (directional) or radius of the light (positional), y range, z/w unused.
	vec4 lights[MAX_LIGHTS * 2];
	ivec2 size;
	uint frame_index;
	uint history_valid; // 1 when the history texture holds the previous frame for this size
	uint light_count;
	uint pad0;
	uint pad1;
	uint pad2;
}
params;

float decode_roughness(float p_encoded) {
	float roughness = p_encoded;
	if (roughness > 0.5) {
		roughness = 1.0 - roughness;
	}
	return roughness / (127.0 / 255.0);
}

vec3 view_pos_from_depth(ivec2 p_pixel, float p_depth) {
	vec4 clip = vec4((vec2(p_pixel) + 0.5) / vec2(params.size) * 2.0 - 1.0, p_depth, 1.0);
	vec4 view = params.inv_projection * clip;
	return view.xyz / view.w;
}

#ifdef MODE_TRACE

layout(rgba16f, set = 0, binding = 2) uniform restrict writeonly image2D output_raw; // visibility of the selected lights, 1 = lit

// Uniform point on the unit disc (concentric mapping, Shirley and Chiu).
vec2 sample_disc(vec2 p_u) {
	vec2 o = p_u * 2.0 - 1.0;
	if (o.x == 0.0 && o.y == 0.0) {
		return vec2(0.0);
	}
	float r;
	float theta;
	if (abs(o.x) > abs(o.y)) {
		r = o.x;
		theta = (PI / 4.0) * (o.y / o.x);
	} else {
		r = o.y;
		theta = PI / 2.0 - (PI / 4.0) * (o.x / o.y);
	}
	return r * vec2(cos(theta), sin(theta));
}

void basis_from_direction(vec3 p_n, out vec3 r_t, out vec3 r_b) {
	vec3 up = abs(p_n.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
	r_t = normalize(cross(up, p_n));
	r_b = cross(p_n, r_t);
}

void main() {
	ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pixel, params.size))) {
		return;
	}

	float depth = texelFetch(source_depth, pixel, 0).x;
	if (depth == 0.0) {
		imageStore(output_raw, pixel, vec4(1.0));
		return;
	}
	vec4 nr = texelFetch(source_normal_roughness, pixel, 0);
	vec3 view_pos = view_pos_from_depth(pixel, depth);
	mat3 v2w = mat3(params.view_to_world);
	vec3 world_pos = (params.view_to_world * vec4(view_pos, 1.0)).xyz;
	vec3 N = normalize(v2w * normalize(nr.xyz * 2.0 - 1.0));
	vec3 origin = world_pos + N * (0.005 + 0.001 * length(view_pos));

	uint rng = pcg_hash(uint(pixel.x) + uint(pixel.y) * uint(params.size.x) ^ pcg_hash(params.frame_index));
	vec4 visibility = vec4(1.0);
	for (uint l = 0u; l < params.light_count; l++) {
		vec4 a = params.lights[l * 2u];
		vec4 b = params.lights[l * 2u + 1u];
		vec2 u = vec2(rand(rng), rand(rng));
		vec3 L;
		float t_max;
		if (a.w < 0.5) {
			// Sun: cone around the direction towards it.
			vec3 T;
			vec3 B;
			basis_from_direction(a.xyz, T, B);
			vec2 d = sample_disc(u) * b.x;
			L = normalize(a.xyz + T * d.x + B * d.y);
			t_max = 10000.0;
		} else {
			vec3 to_light = a.xyz - origin;
			float dist = length(to_light);
			if (dist > b.y) {
				continue; // out of range: no light, nothing to shadow
			}
			vec3 axis = to_light / max(dist, 1e-4);
			vec3 T;
			vec3 B;
			basis_from_direction(axis, T, B);
			vec2 d = sample_disc(u) * b.x;
			vec3 light_point = a.xyz + T * d.x + B * d.y;
			vec3 to_target = light_point - origin;
			t_max = length(to_target);
			L = to_target / max(t_max, 1e-4);
			t_max = max(t_max - 0.01, 0.0);
		}
		if (dot(N, L) <= 0.0) {
			visibility[l] = 0.0;
			continue;
		}
		vec3 tr = ray_query_shadow_transmittance(origin, L, 0.0, t_max, 0xFCu, 2.0, rng);
		visibility[l] = (tr.r + tr.g + tr.b) * (1.0 / 3.0);
	}
	imageStore(output_raw, pixel, visibility);
}

#endif // MODE_TRACE

#ifdef MODE_RESOLVE

layout(set = 0, binding = 2) uniform sampler2D raw_trace;
layout(set = 0, binding = 3) uniform sampler2D history;
layout(rgba16f, set = 0, binding = 4) uniform restrict writeonly image2D output_history;
layout(rgba8, set = 0, binding = 8) uniform restrict writeonly image2D output_visibility;

void main() {
	ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pixel, params.size))) {
		return;
	}

	float depth = texelFetch(source_depth, pixel, 0).x;
	if (depth == 0.0) {
		imageStore(output_visibility, pixel, vec4(1.0));
		imageStore(output_history, pixel, vec4(1.0));
		return;
	}
	vec3 view_pos = view_pos_from_depth(pixel, depth);
	vec3 normal = normalize(texelFetch(source_normal_roughness, pixel, 0).xyz * 2.0 - 1.0);

	// Bilateral 5x5 on the raw samples: neighbours must lie on the same surface (depth plane and normal). The min and
	// max of the 3x3 neighbourhood bound the history so a moving shadow does not leave a trail.
	vec4 sum = vec4(0.0);
	float wsum = 0.0;
	vec4 lo = vec4(1.0);
	vec4 hi = vec4(0.0);
	for (int y = -2; y <= 2; y++) {
		for (int x = -2; x <= 2; x++) {
			ivec2 q = pixel + ivec2(x, y);
			if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, params.size))) {
				continue;
			}
			vec4 s = texelFetch(raw_trace, q, 0);
			if (abs(x) <= 1 && abs(y) <= 1) {
				lo = min(lo, s);
				hi = max(hi, s);
			}
			float qd = texelFetch(source_depth, q, 0).x;
			if (qd == 0.0) {
				continue;
			}
			vec3 qn = normalize(texelFetch(source_normal_roughness, q, 0).xyz * 2.0 - 1.0);
			vec3 qp = view_pos_from_depth(q, qd);
			float plane = abs(dot(normal, qp - view_pos));
			float w = (plane < 0.02 * abs(view_pos.z) + 0.01 ? 1.0 : 0.0) * pow(max(dot(normal, qn), 0.0), 16.0);
			w *= exp(-0.1 * float(x * x + y * y));
			sum += s * w;
			wsum += w;
		}
	}
	vec4 filtered = wsum > 0.0 ? sum / wsum : texelFetch(raw_trace, pixel, 0);

	vec3 world_pos = (params.view_to_world * vec4(view_pos, 1.0)).xyz;
	vec4 prev_clip = params.prev_world_to_clip * vec4(world_pos, 1.0);
	vec2 prev_uv = prev_clip.xy / prev_clip.w * 0.5 + 0.5;
	vec4 result = filtered;
	if (params.history_valid != 0u && prev_clip.w > 0.0 && all(greaterThan(prev_uv, vec2(0.0))) && all(lessThan(prev_uv, vec2(1.0)))) {
		vec4 h = textureLod(history, prev_uv, 0.0);
		h = clamp(h, lo - 0.1, hi + 0.1);
		result = mix(filtered, h, 0.88);
	}
	result = clamp(result, vec4(0.0), vec4(1.0));
	imageStore(output_history, pixel, result);
	imageStore(output_visibility, pixel, result);
}

#endif // MODE_RESOLVE
