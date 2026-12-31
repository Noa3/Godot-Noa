#[compute]

#version 460

#VERSION_DEFINES

// Hybrid ray tracing, reflections (RAYTRACING_MODE_HYBRID). Two passes over the rasterizer's depth and normal_roughness:
//   MODE_TRACE:   one ray query per pixel on smooth surfaces, the hit is shaded with the sun, the sky and its emission.
//   MODE_RESOLVE: spatial filter that widens with roughness, temporal accumulation, and the write into the SSR texture
//                 (premultiplied, tone mapped like SSR so the forward shader needs no change).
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

layout(set = 0, binding = 5, std140) uniform HybridParams {
	mat4 inv_projection; // clip (with depth correction) to view
	mat4 view_to_world;
	mat4 prev_world_to_clip; // previous frame, same depth correction
	vec4 sun_direction; // xyz: world direction towards the sun, w: 1 when there is a sun
	vec4 sun_color; // rgb: color times energy
	vec4 ambient; // rgb: ambient color times energy (when ambient_sky is 0), a: 1 when ambient comes from the sky
	vec4 sky; // x: radiance border size, y: sky energy multiplier, z: max roughness lod, w: max roughness to trace
	ivec2 size;
	uint frame_index;
	uint history_valid; // 1 when the history texture holds the previous frame for this size
	uint ssr_ran; // 1 when screen space reflections already filled the SSR texture: pixels not traced here keep it
	uint ssr_half_size; // 1: the output is the resolved full size texture (plain premultiplied color), 0: tone mapped RB_SSR mip 0
	uint pad1;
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

layout(rgba16f, set = 0, binding = 2) uniform restrict writeonly image2D output_raw; // rgb radiance, a = hit distance (0 = not traced)

#ifdef USE_RADIANCE_OCTMAP_ARRAY
layout(set = 0, binding = 6) uniform texture2DArray radiance_octmap;
#else
layout(set = 0, binding = 6) uniform texture2D radiance_octmap;
#endif
layout(set = 0, binding = 7) uniform sampler radiance_sampler;

vec3 sky_radiance(vec3 p_world_dir, float p_roughness) {
	vec2 border = vec2(params.sky.x, 1.0 - params.sky.x * 2.0);
	vec2 uv = vec3_to_oct_with_border(p_world_dir, border);
	float lod = clamp(p_roughness, 0.0, 1.0) * params.sky.z;
#ifdef USE_RADIANCE_OCTMAP_ARRAY
	float layer;
	float blend = modf(lod, layer);
	vec3 a = textureLod(sampler2DArray(radiance_octmap, radiance_sampler), vec3(uv, layer), 0.0).rgb;
	vec3 b = textureLod(sampler2DArray(radiance_octmap, radiance_sampler), vec3(uv, layer + 1.0), 0.0).rgb;
	return mix(a, b, blend) * params.sky.y;
#else
	return textureLod(sampler2D(radiance_octmap, radiance_sampler), uv, lod).rgb * params.sky.y;
#endif
}

// GGX visible-normal sampling (Heitz 2018), in the tangent frame of N.
vec3 sample_ggx_vndf(vec3 p_view_local, float p_alpha, vec2 p_u) {
	vec3 vh = normalize(vec3(p_alpha * p_view_local.x, p_alpha * p_view_local.y, p_view_local.z));
	float lensq = vh.x * vh.x + vh.y * vh.y;
	vec3 t1 = lensq > 0.0 ? vec3(-vh.y, vh.x, 0.0) * inversesqrt(lensq) : vec3(1.0, 0.0, 0.0);
	vec3 t2 = cross(vh, t1);
	float r = sqrt(p_u.x);
	float phi = 2.0 * PI * p_u.y;
	float tt1 = r * cos(phi);
	float tt2 = r * sin(phi);
	float s = 0.5 * (1.0 + vh.z);
	tt2 = (1.0 - s) * sqrt(1.0 - tt1 * tt1) + s * tt2;
	vec3 nh = tt1 * t1 + tt2 * t2 + sqrt(max(0.0, 1.0 - tt1 * tt1 - tt2 * tt2)) * vh;
	return normalize(vec3(p_alpha * nh.x, p_alpha * nh.y, max(0.0, nh.z)));
}

// Radiance leaving the hit surface towards -ray_dir: emission, the sun with a shadow ray, ambient, and for metals the
// sky in the mirror direction. Surfaces with custom shaders are shaded from their material table entry.
vec3 shade_hit(uint geometry_idx, uint primitive_id, vec2 attrib, mat4x3 w2o, vec3 p_origin, vec3 p_dir, float p_t, inout uint r_rng) {
	vec3 bary = vec3(1.0 - attrib.x - attrib.y, attrib.x, attrib.y);

	GeometryData geom = geometries[geometry_idx];
	uint i0, i1, i2;
	get_triangle_indices_ex(geom, primitive_id, i0, i1, i2);
	vec2 uv = fetch_uv(geom, i0, i1, i2, bary);
	TBNResult tbn = fetch_tbn(geom, i0, i1, i2, bary);

	MaterialData mat = rt_entry_material(geometry_idx);
	uv = uv * mat.uv1_scale.xy + mat.uv1_offset.xy;
	vec4 albedo = vec4(1.0);
	vec3 emission = mat.emission_color * mat.emission_strength;
	if (rt_texture_index(mat.albedo_texture) != 0u) {
		albedo = textureLod(sampler2D(bindless_textures[nonuniformEXT(rt_texture_index(mat.albedo_texture))], SAMPLER_LINEAR_WITH_MIPMAPS_REPEAT), uv, 2.0);
	}
	albedo.rgb *= mat.albedo_color.rgb;
	if (rt_texture_index(mat.emission_texture) != 0u) {
		emission *= textureLod(sampler2D(bindless_textures[nonuniformEXT(rt_texture_index(mat.emission_texture))], SAMPLER_LINEAR_WITH_MIPMAPS_REPEAT), uv, 2.0).rgb;
	}
	vec3 surface = rt_material_surface_params(mat);
	float roughness = surface.x;
	float metallic = surface.y;

	vec3 normal = normalize(tbn.normal * mat3(w2o)); // object normal times the world-to-object matrix = normal matrix
	if (dot(normal, p_dir) > 0.0) {
		normal = -normal;
	}
	vec3 hit_pos = p_origin + p_dir * p_t;

	vec3 diffuse_albedo = albedo.rgb * (1.0 - metallic);
	vec3 light = vec3(0.0);
	if (params.sun_direction.w > 0.5) {
		float n_dot_l = max(dot(normal, params.sun_direction.xyz), 0.0);
		if (n_dot_l > 0.0) {
			vec3 vis = ray_query_shadow_transmittance(hit_pos + normal * 0.01, params.sun_direction.xyz, 0.001, 10000.0, 0xFCu, 2.0, r_rng);
			light += params.sun_color.rgb * n_dot_l * vis;
		}
	}
	vec3 ambient = params.ambient.a > 0.5 ? sky_radiance(normal, 1.0) * params.ambient.rgb : params.ambient.rgb; // a: 1 = from the sky, rgb is then the energy
	light += ambient;

	vec3 color = diffuse_albedo * light + emission;
	if (metallic > 0.0) {
		vec3 reflected = reflect(p_dir, normal);
		color += albedo.rgb * metallic * sky_radiance(reflected, roughness);
	}
	return color;
}

void main() {
	ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pixel, params.size))) {
		return;
	}

	float depth = texelFetch(source_depth, pixel, 0).x;
	vec4 nr = texelFetch(source_normal_roughness, pixel, 0);
	float roughness = decode_roughness(nr.w);
	if (depth == 0.0 || roughness > params.sky.w) {
		imageStore(output_raw, pixel, vec4(0.0));
		return;
	}

	vec3 view_pos = view_pos_from_depth(pixel, depth);
	vec3 view_normal = normalize(nr.xyz * 2.0 - 1.0);
	mat3 v2w = mat3(params.view_to_world);
	vec3 world_pos = (params.view_to_world * vec4(view_pos, 1.0)).xyz;
	vec3 N = normalize(v2w * view_normal);
	vec3 V = normalize(params.view_to_world[3].xyz - world_pos);

	uint rng = pcg_hash(uint(pixel.x) + uint(pixel.y) * uint(params.size.x) ^ pcg_hash(params.frame_index));
	vec3 R;
	if (roughness < 0.03) {
		R = reflect(-V, N);
	} else {
		vec3 up = abs(N.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
		vec3 T = normalize(cross(up, N));
		vec3 B = cross(N, T);
		vec3 v_local = vec3(dot(V, T), dot(V, B), dot(V, N));
		vec3 h_local = sample_ggx_vndf(v_local, roughness * roughness, vec2(rand(rng), rand(rng)));
		vec3 H = T * h_local.x + B * h_local.y + N * h_local.z;
		R = reflect(-V, H);
		if (dot(R, N) <= 0.0) {
			imageStore(output_raw, pixel, vec4(0.0));
			return;
		}
	}

	vec3 origin = world_pos + N * (0.002 + 0.0005 * length(view_pos));
	rayQueryEXT rq;
	rayQueryInitializeEXT(rq, tlas, gl_RayFlagsNoOpaqueEXT, 0x01u, origin, 0.0, R, 10000.0);
	float hit_t = 0.0;
	while (rayQueryProceedEXT(rq)) {
		if (rayQueryGetIntersectionTypeEXT(rq, false) != gl_RayQueryCandidateIntersectionTriangleEXT) {
			continue;
		}
		uint geometry_idx = RT_RQ_GEOMETRY_IDX(rq, false);
		uint mat_flags = rt_entry_material_flags(geometry_idx);
		if ((mat_flags & (RT_MAT_FLAG_TRANSPARENT | RT_MAT_FLAG_ALPHA_SCISSOR)) == 0u) {
			rayQueryConfirmIntersectionEXT(rq);
		} else if ((mat_flags & RT_MAT_FLAG_TRANSPARENT) == 0u) {
			// Alpha scissor: the same test as the shadow rays.
			if (ray_query_alpha_test(geometry_idx, rayQueryGetIntersectionPrimitiveIndexEXT(rq, false), rayQueryGetIntersectionBarycentricsEXT(rq, false))) {
				rayQueryConfirmIntersectionEXT(rq);
			}
		}
		// Blended surfaces are not reflected in this version, the ray goes through them.
	}

	vec3 radiance;
	if (rayQueryGetIntersectionTypeEXT(rq, true) == gl_RayQueryCommittedIntersectionTriangleEXT) {
		hit_t = rayQueryGetIntersectionTEXT(rq, true);
		radiance = shade_hit(RT_RQ_GEOMETRY_IDX(rq, true), rayQueryGetIntersectionPrimitiveIndexEXT(rq, true), rayQueryGetIntersectionBarycentricsEXT(rq, true), rayQueryGetIntersectionWorldToObjectEXT(rq, true), origin, R, hit_t, rng);
	} else {
		radiance = sky_radiance(R, roughness);
		hit_t = 10000.0;
	}
	// Keep fireflies of the single sample bounded.
	float lum = dot(radiance, vec3(0.2126, 0.7152, 0.0722));
	radiance *= min(1.0, 64.0 / max(lum, 1e-4));
	imageStore(output_raw, pixel, vec4(radiance, max(hit_t, 1e-3)));
}

#endif // MODE_TRACE

#ifdef MODE_RESOLVE

layout(set = 0, binding = 2) uniform sampler2D raw_trace;
layout(set = 0, binding = 3) uniform sampler2D history;
layout(rgba16f, set = 0, binding = 4) uniform restrict writeonly image2D output_history;
layout(rgba16f, set = 0, binding = 8) uniform restrict writeonly image2D output_ssr;
layout(r8, set = 0, binding = 9) uniform restrict writeonly image2D output_mip_level;

void main() {
	ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pixel, params.size))) {
		return;
	}

	vec4 center = texelFetch(raw_trace, pixel, 0);
	float depth = texelFetch(source_depth, pixel, 0).x;
	vec4 nr = texelFetch(source_normal_roughness, pixel, 0);
	if (center.a <= 0.0 || depth == 0.0) {
		// Not traced here: screen space reflections keep the pixel when they ran, otherwise it holds nothing.
		if (params.ssr_ran == 0u) {
			imageStore(output_ssr, pixel, vec4(0.0));
			imageStore(output_mip_level, pixel, vec4(0.0));
		}
		imageStore(output_history, pixel, vec4(0.0));
		return;
	}

	float roughness = decode_roughness(nr.w);
	vec3 view_pos = view_pos_from_depth(pixel, depth);
	vec3 normal = normalize(nr.xyz * 2.0 - 1.0);

	// Spatial filter: 7x7 taps whose spacing grows with roughness (smooth surfaces keep their detail); neighbours must
	// lie on the same surface (depth plane and normal). Mirror-like pixels also compare the ray length, rough ones
	// must not: most of their rays miss and a few hit, and blending those is the whole point.
	int taps = roughness < 0.05 ? 0 : 3;
	int spacing = clamp(int(roughness * 10.0), 1, 4);
	vec3 sum = vec3(0.0);
	float wsum = 0.0;
	for (int y = -taps; y <= taps; y++) {
		for (int x = -taps; x <= taps; x++) {
			ivec2 q = pixel + ivec2(x, y) * spacing;
			if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, params.size))) {
				continue;
			}
			vec4 s = texelFetch(raw_trace, q, 0);
			if (s.a <= 0.0) {
				continue;
			}
			float qd = texelFetch(source_depth, q, 0).x;
			vec3 qn = normalize(texelFetch(source_normal_roughness, q, 0).xyz * 2.0 - 1.0);
			vec3 qp = view_pos_from_depth(q, qd);
			float plane = abs(dot(normal, qp - view_pos));
			float w = (plane < 0.02 * abs(view_pos.z) + 0.01 ? 1.0 : 0.0) * pow(max(dot(normal, qn), 0.0), 16.0);
			if (roughness < 0.1) {
				w *= exp(-abs(log(s.a / center.a)) * 2.0);
			}
			sum += s.rgb * w;
			wsum += w;
		}
	}
	vec3 filtered = wsum > 0.0 ? sum / wsum : center.rgb;

	// Temporal accumulation with reprojection.
	vec3 world_pos = (params.view_to_world * vec4(view_pos, 1.0)).xyz;
	vec4 prev_clip = params.prev_world_to_clip * vec4(world_pos, 1.0);
	vec2 prev_uv = prev_clip.xy / prev_clip.w * 0.5 + 0.5;
	vec3 result = filtered;
	if (params.history_valid != 0u && all(greaterThan(prev_uv, vec2(0.0))) && all(lessThan(prev_uv, vec2(1.0)))) {
		vec4 h = textureLod(history, prev_uv, 0.0);
		if (h.a > 0.0) {
			// Reject history that is far from what this frame sees (a moving object, a changed reflection).
			float lum_new = dot(filtered, vec3(0.2126, 0.7152, 0.0722));
			float lum_old = dot(h.rgb, vec3(0.2126, 0.7152, 0.0722));
			float diff = abs(lum_new - lum_old) / (max(lum_new, lum_old) + 0.05);
			float keep = roughness < 0.05 ? 0.5 : 0.9;
			keep *= 1.0 - smoothstep(0.35 + roughness * 3.0, 0.8 + roughness * 3.0, diff);
			result = mix(filtered, h.rgb, keep);
		}
	}
	imageStore(output_history, pixel, vec4(result, 1.0));

	// The forward shader reads the SSR texture as premultiplied, tone mapped (divided by 1 + luminance) color.
	float coverage = 1.0 - smoothstep(0.55 * params.sky.w, params.sky.w, roughness);
	vec3 premul = result * coverage;
	if (params.ssr_half_size == 0u) {
		premul /= 1.0 + dot(premul, vec3(0.2126, 0.7152, 0.0722));
	}
	imageStore(output_ssr, pixel, vec4(premul, coverage));
	imageStore(output_mip_level, pixel, vec4(0.0));
}

#endif // MODE_RESOLVE
