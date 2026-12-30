#[compute]

#version 460

#VERSION_DEFINES

#ifdef BBLIGHT_RT
// BBLight RT probes: the probe rays are ray queries against the scene acceleration structure (rt_scene_request.h) instead of marching the SDF.
#extension GL_EXT_ray_query : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference2 : require
#extension GL_ARB_gpu_shader_int64 : require
#extension GL_EXT_nonuniform_qualifier : require
#endif

#include "../oct_inc.glsl"

#ifdef BBLIGHT_RT
#include "../raytracing/raytracing_inc.glsl"
#endif

// Separate #ifdef block: the include sorter of pre-commit would swap the two lines otherwise, and the hit helpers need the first.
#ifdef BBLIGHT_RT
#include "../raytracing/raytracing_hit_inc.glsl"

layout(set = 2, binding = 0) uniform accelerationStructureEXT tlas;

layout(set = 2, binding = 1, std430) readonly buffer GeometryBuffer {
	GeometryData geometries[];
};

layout(set = 2, binding = 2, std430) readonly buffer MaterialBuffer {
	MaterialData materials[];
};

#include "../raytracing/raytracing_entry_material_inc.glsl"

layout(set = 2, binding = 3) uniform sampler SAMPLER_LINEAR_WITH_MIPMAPS_REPEAT;

// The lights of SDFGI, as the direct light pass of the cascades reads them (the list of the outermost cascade, which holds all of them).
#define LIGHT_TYPE_DIRECTIONAL 0
#define LIGHT_TYPE_OMNI 1
#define LIGHT_TYPE_SPOT 2
#define LIGHT_TYPE_AREA 3

struct Light {
	vec3 color;
	float energy;

	vec3 direction;
	bool has_shadow;

	vec3 position;
	float attenuation;

	uint type;
	float cos_spot_angle;
	float inv_spot_attenuation;
	float radius;

	vec4 area_width;
	vec4 area_height;
	vec4 area_projector_rect;
};

layout(set = 2, binding = 4, std140) buffer restrict readonly Lights {
	Light data[];
}
lights;

layout(set = 3, binding = 0) uniform texture2D bindless_textures[];

#include "../raytracing/raytracing_shadow_query_inc.glsl"

float bblight_omni_attenuation(float distance, float inv_range, float decay) {
	float nd = distance * inv_range;
	nd *= nd;
	nd *= nd; // nd^4
	nd = max(1.0 - nd, 0.0);
	nd *= nd; // nd^2
	return nd * pow(max(distance, 0.0001), -decay);
}

// Area lights: the same LTC diffuse integral as the lighting of the SDFGI light cache and the scene, here with the real surface normal of the hit.
layout(set = 2, binding = 5) uniform texture2D area_light_atlas;

#include "../area_lights_inc.glsl"

// Random numbers of the current probe ray, set by main(): a point on an area light for the shadow ray.
vec2 bblight_rt_light_rand = vec2(0.0);
// Factor of area lights, set by main() (params is declared further down).
float bblight_rt_area_scale = 0.5;

// Light i of SDFGI at a surface point, before the shadow test: colour x energy x attenuation x cosine, the same light model as the direct light
// pass of the light cache. p_world is in world space, p_ym is the y stretch of the cascades. Returns false when the light does not reach the point.
bool bblight_rt_light_term(uint i, vec3 p_world, vec3 p_normal, float p_ym, out vec3 r_term, out vec3 r_to_light, out float r_distance) {
	r_distance = 1e4;
	float attenuation = 1.0;
	uint type = lights.data[i].type;
	if (type == LIGHT_TYPE_DIRECTIONAL) {
		r_to_light = normalize(-vec3(lights.data[i].direction.x, lights.data[i].direction.y / p_ym, lights.data[i].direction.z));
	} else if (type == LIGHT_TYPE_OMNI || type == LIGHT_TYPE_SPOT) {
		vec3 light_pos = vec3(lights.data[i].position.x, lights.data[i].position.y / p_ym, lights.data[i].position.z);
		vec3 rel = light_pos - p_world;
		r_distance = length(rel);
		r_to_light = rel / max(r_distance, 1e-4);
		attenuation = bblight_omni_attenuation(r_distance, 1.0 / lights.data[i].radius, lights.data[i].attenuation);
		if (type == LIGHT_TYPE_SPOT) {
			vec3 spot_dir = normalize(lights.data[i].direction); // Positional lights keep their world direction (only their position is stretched, only directional lights get a stretched direction).
			float cos_angle = dot(-r_to_light, spot_dir);
			if (cos_angle < lights.data[i].cos_spot_angle) {
				return false;
			}
			float scos = max(cos_angle, lights.data[i].cos_spot_angle);
			float spot_rim = max(0.0001, (1.0 - scos) / (1.0 - lights.data[i].cos_spot_angle));
			attenuation *= 1.0 - pow(spot_rim, lights.data[i].inv_spot_attenuation);
		}
	} else if (type == LIGHT_TYPE_AREA) {
		// World space: the area vectors and the direction are world vectors, only the position is stretched like the cascades.
		vec3 area_width = lights.data[i].area_width.xyz;
		vec3 area_height = lights.data[i].area_height.xyz;
		if (dot(area_width, area_width) < 1e-7 || dot(area_height, area_height) < 1e-7) {
			return false;
		}
		vec3 area_dir = normalize(lights.data[i].direction);
		vec3 center = vec3(lights.data[i].position.x, lights.data[i].position.y / p_ym, lights.data[i].position.z);
		if (dot(area_dir, p_world - center) <= 0.0) {
			return false; // behind the light
		}
		vec3 w_norm = normalize(area_width);
		vec3 h_norm = normalize(area_height);
		// The shadow ray goes to a random point of the light (a new one per probe ray and frame, the probes average over time), not to the closest one:
		// the closest point alone made large lights 22 % too dark in the closed test room (one random point: 9 %).
		vec2 closest = (bblight_rt_light_rand - 0.5) * vec2(length(area_width), length(area_height));
		vec3 rel_target = center + closest.x * w_norm + closest.y * h_norm - p_world;
		r_distance = length(rel_target);
		r_to_light = r_distance < 1e-4 ? area_dir : rel_target / r_distance;
		if (r_distance * lights.data[i].inv_spot_attenuation >= 1.0) {
			return false; // out of range
		}
		vec3 points[4];
		points[0] = center - 0.5 * area_width - 0.5 * area_height - p_world;
		points[1] = center + 0.5 * area_width - 0.5 * area_height - p_world;
		points[2] = center + 0.5 * area_width + 0.5 * area_height - p_world;
		points[3] = center - 0.5 * area_width + 0.5 * area_height - p_world;
		float ltc = 0.0;
		vec3 tex_color = vec3(1.0);
		ltc_evaluate_diff(p_normal, points, lights.data[i].area_projector_rect, lights.data[i].cos_spot_angle, area_light_atlas, SAMPLER_LINEAR_WITH_MIPMAPS_REPEAT, ltc, tex_color);
		float area_attenuation = bblight_omni_attenuation(r_distance, 1.0 / lights.data[i].radius, lights.data[i].attenuation - 2.0) * ltc;
		if (area_attenuation < 0.001) {
			return false;
		}
		// The scene lighting divides the LTC integral by 2 pi and multiplies the light colour by pi (non-physical units; physical units: no pi, but the light
		// buffer holds energy / 2 pi). The integral of ltc_evaluate_diff is not divided, so the same result needs 1 / 2 pi times pi, or 1 / 2 pi alone. (Bit 9 of
		// bblight_flags: physical light units.) Checked against the raster renderer in a minimal scene: one white wall, one area light, no bounce.
		r_term = lights.data[i].color * lights.data[i].energy * tex_color * (area_attenuation * bblight_rt_area_scale);
		return true;
	} else {
		return false;
	}
	float n_dot_l = max(dot(p_normal, r_to_light), 0.0);
	if (attenuation * n_dot_l < 0.001) {
		return false;
	}
	r_term = lights.data[i].color * lights.data[i].energy * (attenuation * n_dot_l);
	return true;
}

// Number of lights per hit that get a shadow ray: the strongest ones at that point. Weaker lights are left out (a budget, not a leak).
#define BBLIGHT_RT_SHADOW_LIGHTS 4

// Direct light that a surface point sends back (before the albedo), with a shadow ray for each of the strongest lights.
vec3 bblight_rt_direct_light(vec3 p_world, vec3 p_normal, uint p_count, float p_ym, float p_bias) {
	// Pass 1: the BBLIGHT_RT_SHADOW_LIGHTS-th strongest term (a lights buffer is not sorted by strength).
	float best[BBLIGHT_RT_SHADOW_LIGHTS];
	for (int k = 0; k < BBLIGHT_RT_SHADOW_LIGHTS; k++) {
		best[k] = 0.0;
	}
	if (p_count > uint(BBLIGHT_RT_SHADOW_LIGHTS)) {
		for (uint i = 0u; i < p_count; i++) {
			vec3 term;
			vec3 to_light;
			float dist;
			if (bblight_rt_light_term(i, p_world, p_normal, p_ym, term, to_light, dist)) {
				float lum = dot(term, vec3(0.2126, 0.7152, 0.0722));
				for (int k = 0; k < BBLIGHT_RT_SHADOW_LIGHTS; k++) {
					if (lum > best[k]) {
						float t = best[k];
						best[k] = lum;
						lum = t;
					}
				}
			}
		}
	}
	float threshold = p_count > uint(BBLIGHT_RT_SHADOW_LIGHTS) ? best[BBLIGHT_RT_SHADOW_LIGHTS - 1] : 0.0;

	vec3 total = vec3(0.0);
	for (uint i = 0u; i < p_count; i++) {
		vec3 term;
		vec3 to_light;
		float light_distance;
		if (!bblight_rt_light_term(i, p_world, p_normal, p_ym, term, to_light, light_distance)) {
			continue;
		}
		if (dot(term, vec3(0.2126, 0.7152, 0.0722)) < threshold) {
			continue;
		}
		if (lights.data[i].has_shadow) {
			rayQueryEXT sq;
			rayQueryInitializeEXT(sq, tlas, gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsOpaqueEXT, 0xFF, p_world + p_normal * p_bias, 0.0, to_light, max(light_distance - 2.0 * p_bias, 0.001));
			while (rayQueryProceedEXT(sq)) {
			}
			if (rayQueryGetIntersectionTypeEXT(sq, true) != gl_RayQueryCommittedIntersectionNoneEXT) {
				continue;
			}
		}
		total += term;
	}
	return total;
}

// Albedo and emission of a hit (same fetch as ray_query_surface, plus the emission of the material; emission texture on UV1 only).
void bblight_rt_surface(uint p_geometry, uint p_primitive, vec2 p_bary, out vec3 r_albedo, out vec3 r_emission) {
	vec3 bary = vec3(1.0 - p_bary.x - p_bary.y, p_bary.x, p_bary.y);
	GeometryData geom = geometries[p_geometry];
	uint i0, i1, i2;
	get_triangle_indices_ex(geom, p_primitive, i0, i1, i2);
	vec2 uv = fetch_uv(geom, i0, i1, i2, bary);
	MaterialData mat = rt_entry_material(p_geometry);
	uv = uv * mat.uv1_scale.xy + mat.uv1_offset.xy;
	vec4 albedo = textureLod(sampler2D(bindless_textures[nonuniformEXT(rt_texture_index(mat.albedo_texture))], SAMPLER_LINEAR_WITH_MIPMAPS_REPEAT), uv, 3.0);
	albedo *= mat.albedo_color;
	if ((mat.flags & RT_MAT_BLEND_CLASS_MASK) == RT_BLEND_CLASS_PREMULT && albedo.a > 1e-6) {
		albedo.rgb /= albedo.a;
	}
	r_albedo = clamp(albedo.rgb, vec3(0.0), vec3(1.0));
	r_emission = vec3(0.0);
	if (mat.emission_strength > 0.0) {
		vec3 tex = vec3(0.0);
		if ((mat.flags & RT_MAT_FLAG_HAS_EMISSION_TEX) != 0u) {
			tex = textureLod(sampler2D(bindless_textures[nonuniformEXT(rt_texture_index(mat.emission_texture))], SAMPLER_LINEAR_WITH_MIPMAPS_REPEAT), uv, 3.0).rgb;
		}
		vec3 e = (mat.flags & RT_MAT_FLAG_EMISSION_ADD) != 0u ? mat.emission_color + tex : mat.emission_color * tex;
		r_emission = e * mat.emission_strength;
	}
}
#endif

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

#define MAX_CASCADES 8

layout(set = 0, binding = 1) uniform texture3D sdf_cascades[MAX_CASCADES];
#ifndef MODE_RAYLOG
layout(set = 0, binding = 2) uniform texture3D light_cascades[MAX_CASCADES];
layout(set = 0, binding = 3) uniform texture3D aniso0_cascades[MAX_CASCADES];
layout(set = 0, binding = 4) uniform texture3D aniso1_cascades[MAX_CASCADES];
#endif

layout(set = 0, binding = 6) uniform sampler linear_sampler;

struct CascadeData {
	vec3 offset; //offset of (0,0,0) in world coordinates
	float to_cell; // 1/bounds * grid_size
	ivec3 probe_world_offset;
	uint pad;
	vec4 pad2;
};

layout(set = 0, binding = 7, std140) uniform Cascades {
	CascadeData data[MAX_CASCADES];
}
cascades;

#ifdef MODE_RAYLOG
// Diagnostics (debug builds only): the steps of one probe ray, written for a comparison with the same ray marched on the CPU.
layout(set = 0, binding = 15, std430) restrict buffer RayLog {
	float data[];
}
ray_log;
#endif

#ifndef MODE_RAYLOG
layout(r32ui, set = 0, binding = 8) uniform restrict uimage2DArray lightprobe_texture_data;
layout(rgba16i, set = 0, binding = 9) uniform restrict iimage2DArray lightprobe_history_texture;
layout(rgba32i, set = 0, binding = 10) uniform restrict iimage2D lightprobe_average_texture;

//used for scrolling
layout(rgba16i, set = 0, binding = 11) uniform restrict iimage2DArray lightprobe_history_scroll_texture;
layout(rgba32i, set = 0, binding = 12) uniform restrict iimage2D lightprobe_average_scroll_texture;

layout(rgba32i, set = 0, binding = 13) uniform restrict iimage2D lightprobe_average_parent_texture;

layout(rgba16f, set = 0, binding = 14) uniform restrict writeonly image2DArray lightprobe_ambient_texture;

#ifdef USE_RADIANCE_OCTMAP_ARRAY
layout(set = 1, binding = 0) uniform texture2DArray sky_irradiance;
#else
layout(set = 1, binding = 0) uniform texture2D sky_irradiance;
#endif
layout(set = 1, binding = 1) uniform sampler linear_sampler_mipmaps;

#endif // !MODE_RAYLOG

#define HISTORY_BITS 10

#define SKY_FLAGS_MODE_COLOR 0x01
#define SKY_FLAGS_MODE_SKY 0x02
#define SKY_FLAGS_ORIENTATION_SIGN 0x04

layout(push_constant, std430) uniform Params {
	vec3 grid_size;
	uint max_cascades;

	uint probe_axis_size;
	uint cascade;
	uint history_index;
	uint history_size;

	uint ray_count;
	float ray_bias;
	ivec2 image_size;

	ivec3 world_offset;
	uint sky_flags;

	ivec3 scroll;
	float sky_energy;

	vec3 sky_color_or_orientation;
	float y_mult;

	vec2 sky_irradiance_border_size;
	bool store_ambient_texture;
	// Bit 0: BBLight is on, probes inside geometry see nothing. Bits 1 to 6 (with BBLight on):
	// 1 hits count at a distance of half a cell, 2 half steps, 3 the hit face is the one that looks at the ray (default on),
	// 4 the probes show the share of escaping, front and back facing rays instead of light (debug), 5 hits ignore the face weights (debug),
	// 6 hits count at a distance of one cell (default on). Debug builds can flip each of them with the environment variable BBLIGHT_VARIANT.
	// Bit 7: debug builds only, filter the 3D textures by hand (BBLIGHT_EMU).
	// Bit 8: RT probes only, the hit is shaded directly (albedo times the lights of SDFGI with a shadow ray) instead of read from the light cache. The scroll field
	// then holds in x the read offset of the light cache (1/16 cells), in y the bounce feedback x 1000 and in z the number of lights.
	uint bblight_flags;
}
params;

#ifdef BBLIGHT_RT
#define RT_HIT_OFFSET (float(params.scroll.x) / 16.0) // Cells inside the surface where the light cache is read (the otherwise unused scroll field).
#endif

#ifndef PI // The ray tracing includes define it.
const float PI = 3.14159265f;
#endif

// Debug builds only: filter the 3D textures by hand (eight texelFetch), as a real GPU does, for machines whose sampler returns the nearest texel
// (lavapipe). Switched by bit 7 of bblight_flags (environment variable BBLIGHT_EMU).
#ifdef BBLIGHT_EMU_FILTER
vec4 emu_filter(uint p_kind, uint p_cascade, vec3 p_uvw) {
	vec3 p = p_uvw * params.grid_size - 0.5;
	ivec3 i0 = ivec3(floor(p));
	vec3 f = p - vec3(i0);
	ivec3 mx = ivec3(params.grid_size) - 1;
	vec4 r = vec4(0.0);
	for (int k = 0; k < 8; k++) {
		ivec3 o = ivec3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
		ivec3 q = clamp(i0 + o, ivec3(0), mx);
		float w = (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y) * (o.z == 1 ? f.z : 1.0 - f.z);
		vec4 v;
		if (p_kind == 0u) {
			v = texelFetch(sampler3D(sdf_cascades[p_cascade], linear_sampler), q, 0);
#ifndef MODE_RAYLOG
		} else if (p_kind == 1u) {
			v = texelFetch(sampler3D(light_cascades[p_cascade], linear_sampler), q, 0);
		} else if (p_kind == 2u) {
			v = texelFetch(sampler3D(aniso0_cascades[p_cascade], linear_sampler), q, 0);
		} else {
			v = texelFetch(sampler3D(aniso1_cascades[p_cascade], linear_sampler), q, 0);
#else
		} else {
			v = vec4(0.0);
#endif
		}
		r += w * v;
	}
	return r;
}
#define SDF_TEX(m_c, m_uvw) (((params.bblight_flags & 128u) != 0u) ? emu_filter(0u, m_c, m_uvw) : texture(sampler3D(sdf_cascades[m_c], linear_sampler), m_uvw))
#define LIGHT_TEX(m_c, m_uvw) (((params.bblight_flags & 128u) != 0u) ? emu_filter(1u, m_c, m_uvw) : texture(sampler3D(light_cascades[m_c], linear_sampler), m_uvw))
#define ANISO0_TEX(m_c, m_uvw) (((params.bblight_flags & 128u) != 0u) ? emu_filter(2u, m_c, m_uvw) : texture(sampler3D(aniso0_cascades[m_c], linear_sampler), m_uvw))
#define ANISO1_TEX(m_c, m_uvw) (((params.bblight_flags & 128u) != 0u) ? emu_filter(3u, m_c, m_uvw) : texture(sampler3D(aniso1_cascades[m_c], linear_sampler), m_uvw))
#else
#define SDF_TEX(m_c, m_uvw) texture(sampler3D(sdf_cascades[m_c], linear_sampler), m_uvw)
#define LIGHT_TEX(m_c, m_uvw) texture(sampler3D(light_cascades[m_c], linear_sampler), m_uvw)
#define ANISO0_TEX(m_c, m_uvw) texture(sampler3D(aniso0_cascades[m_c], linear_sampler), m_uvw)
#define ANISO1_TEX(m_c, m_uvw) texture(sampler3D(aniso1_cascades[m_c], linear_sampler), m_uvw)
#endif

const float GOLDEN_ANGLE = PI * (3.0 - sqrt(5.0));

vec3 vogel_hemisphere(uint p_index, uint p_count, float p_offset) {
	float r = sqrt(float(p_index) + 0.5f) / sqrt(float(p_count));
	float theta = float(p_index) * GOLDEN_ANGLE + p_offset;
	float y = cos(r * PI * 0.5);
	float l = sin(r * PI * 0.5);
	return vec3(l * cos(theta), l * sin(theta), y * (float(p_index & 1) * 2.0 - 1.0));
}

uvec3 hash3(uvec3 x) {
	x = ((x >> 16) ^ x) * 0x45d9f3b;
	x = ((x >> 16) ^ x) * 0x45d9f3b;
	x = (x >> 16) ^ x;
	return x;
}

float hashf3(vec3 co) {
	return fract(sin(dot(co, vec3(12.9898, 78.233, 137.13451))) * 43758.5453);
}

vec3 octahedron_encode(vec2 f) {
	// https://twitter.com/Stubbesaurus/status/937994790553227264
	f = f * 2.0 - 1.0;
	vec3 n = vec3(f.x, f.y, 1.0f - abs(f.x) - abs(f.y));
	float t = clamp(-n.z, 0.0, 1.0);
	n.x += n.x >= 0 ? -t : t;
	n.y += n.y >= 0 ? -t : t;
	return normalize(n);
}

uint rgbe_encode(vec3 color) {
	const float pow2to9 = 512.0f;
	const float B = 15.0f;
	const float N = 9.0f;
	const float LN2 = 0.6931471805599453094172321215;

	float cRed = clamp(color.r, 0.0, 65408.0);
	float cGreen = clamp(color.g, 0.0, 65408.0);
	float cBlue = clamp(color.b, 0.0, 65408.0);

	float cMax = max(cRed, max(cGreen, cBlue));

	float expp = max(-B - 1.0f, floor(log(cMax) / LN2)) + 1.0f + B;

	float sMax = floor((cMax / pow(2.0f, expp - B - N)) + 0.5f);

	float exps = expp + 1.0f;

	if (0.0 <= sMax && sMax < pow2to9) {
		exps = expp;
	}

	float sRed = floor((cRed / pow(2.0f, exps - B - N)) + 0.5f);
	float sGreen = floor((cGreen / pow(2.0f, exps - B - N)) + 0.5f);
	float sBlue = floor((cBlue / pow(2.0f, exps - B - N)) + 0.5f);
	return (uint(sRed) & 0x1FF) | ((uint(sGreen) & 0x1FF) << 9) | ((uint(sBlue) & 0x1FF) << 18) | ((uint(exps) & 0x1F) << 27);
}

struct SH {
#if (SH_SIZE == 16)
	float c[48];
#else
	float c[28];
#endif
};

shared SH sh_accum[64]; //8x8

#ifdef MODE_RAYLOG
void main() {
	if (gl_GlobalInvocationID.x != 0u || gl_GlobalInvocationID.y != 0u) {
		return;
	}
	// The probe cell is passed in scroll, the ray direction in sky_color_or_orientation. Same marching as MODE_PROCESS.
	float probe_cell_size = float(params.grid_size.x / float(params.probe_axis_size - 1)) / cascades.data[params.cascade].to_cell;
	vec3 probe_pos = cascades.data[params.cascade].offset + vec3(params.scroll) * probe_cell_size;
	vec3 pos_to_uvw = 1.0 / params.grid_size;
	vec3 ray_dir = params.sky_color_or_orientation;
	vec3 ray_pos = probe_pos;
	vec3 inv_dir = 1.0 / ray_dir;
	bool hit = false;
	uint hit_cascade = 0;
	vec3 abs_ray_dir = abs(ray_dir);
	ray_pos += ray_dir * 1.0 / max(abs_ray_dir.x, max(abs_ray_dir.y, abs_ray_dir.z)) * params.ray_bias / cascades.data[params.cascade].to_cell;
	float hit_distance = (params.bblight_flags & 64u) != 0u ? 1.0 : ((params.bblight_flags & 2u) != 0u ? 0.5 : 0.05);
	float step_scale = (params.bblight_flags & 4u) != 0u ? 0.5 : 1.0;
	uint steps = 0;
	for (uint j = params.cascade; j < params.max_cascades; j++) {
		vec3 pos = (ray_pos - cascades.data[j].offset) * cascades.data[j].to_cell;
		if (any(lessThan(pos, vec3(0.0))) || any(greaterThanEqual(pos, params.grid_size))) {
			continue;
		}
		vec3 t0 = -pos * inv_dir;
		vec3 t1 = (params.grid_size - pos) * inv_dir;
		vec3 tmax = max(t0, t1);
		float max_advance = min(tmax.x, min(tmax.y, tmax.z));
		float advance = 0.0;
		while (advance < max_advance) {
			vec3 uvw = (pos + ray_dir * advance) * pos_to_uvw;
			float distance = SDF_TEX(j, uvw).r * 255.0 - 1.0;
			if (steps < 48u) {
				uint o = 8u + steps * 6u;
				ray_log.data[o + 0] = float(j);
				ray_log.data[o + 1] = advance;
				ray_log.data[o + 2] = uvw.x * params.grid_size.x;
				ray_log.data[o + 3] = uvw.y * params.grid_size.x;
				ray_log.data[o + 4] = uvw.z * params.grid_size.x;
				ray_log.data[o + 5] = distance;
			}
			steps++;
			if (distance < hit_distance) {
				hit = true;
				break;
			}
			advance += distance * step_scale;
			if (steps > 400u) {
				break;
			}
		}
		if (hit) {
			hit_cascade = j;
			break;
		}
		pos += ray_dir * max_advance;
		pos /= cascades.data[j].to_cell;
		pos += cascades.data[j].offset;
		ray_pos = pos;
	}
	ray_log.data[0] = float(steps);
	ray_log.data[1] = hit ? 1.0 : 0.0;
	ray_log.data[2] = float(hit_cascade);
	return;
}
#else
#ifdef BBLIGHT_RT
vec3 bblight_rgbe_decode(uint p_rgbe) {
	vec3 m = vec3(uvec3(p_rgbe & 0x1ffu, (p_rgbe >> 9) & 0x1ffu, (p_rgbe >> 18) & 0x1ffu));
	return m * exp2(float(p_rgbe >> 27) - 24.0);
}

// Bounce light for a directly shaded hit: the irradiance that the probes of a cascade stored last frame, for the surface normal, blended over the 8 probes around the
// hit (the same source the light cache uses for its bounce feedback). A probe that the hit cannot see (a ray to it is blocked) gets no weight, so a thin wall does not
// pass the light of the other side. p_grid is the hit in cell units of the cascade, p_normal in cascade space, p_origin and p_normal_world in world space.
vec3 bblight_rt_bounce(uint p_cascade, vec3 p_grid, vec3 p_normal, vec3 p_origin, float p_ym) {
	vec3 pos = p_grid * float(params.probe_axis_size - 1u) / params.grid_size;
	pos = clamp(pos, vec3(0.0), vec3(float(params.probe_axis_size) - 1.001));
	ivec3 base = ivec3(pos);
	vec3 frac = pos - vec3(base);
	vec2 oct = vec3_to_oct(p_normal);
	ivec2 oct_texel = clamp(ivec2(oct * float(OCT_SIZE)), ivec2(0), ivec2(OCT_SIZE - 1));
	float probe_cell_size = (params.grid_size.x / float(params.probe_axis_size - 1u)) / cascades.data[p_cascade].to_cell;
	vec3 accum = vec3(0.0);
	float weight_sum = 0.0;
	for (int j = 0; j < 8; j++) {
		ivec3 o = (ivec3(j) >> ivec3(0, 1, 2)) & ivec3(1);
		ivec3 pp = base + o;
		vec3 w3 = mix(vec3(1.0) - frac, frac, vec3(o));
		float w = w3.x * w3.y * w3.z;
		if (w < 0.02) {
			continue;
		}
		vec3 probe_c = cascades.data[p_cascade].offset + vec3(pp) * probe_cell_size;
		vec3 probe_w = vec3(probe_c.x, probe_c.y / p_ym, probe_c.z);
		vec3 to_probe = probe_w - p_origin;
		float dist = length(to_probe);
		rayQueryEXT vq;
		rayQueryInitializeEXT(vq, tlas, gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsOpaqueEXT, 0xFF, p_origin, 0.0, to_probe / max(dist, 1e-4), max(dist - 0.01, 0.001));
		while (rayQueryProceedEXT(vq)) {
		}
		if (rayQueryGetIntersectionTypeEXT(vq, true) != gl_RayQueryCommittedIntersectionNoneEXT) {
			continue;
		}
		ivec2 tex = ivec2(pp.x + pp.z * int(params.probe_axis_size), pp.y) * (OCT_SIZE + 2) + ivec2(1) + oct_texel;
		accum += bblight_rgbe_decode(imageLoad(lightprobe_texture_data, ivec3(tex, int(p_cascade))).r) * w;
		weight_sum += w;
	}
	return weight_sum > 0.0 ? accum / weight_sum : vec3(0.0);
}
#endif

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pos, params.image_size))) { //too large, do nothing
		return;
	}

	uint probe_index = gl_LocalInvocationID.x + gl_LocalInvocationID.y * 8;

#ifdef MODE_PROCESS

	float probe_cell_size = float(params.grid_size.x / float(params.probe_axis_size - 1)) / cascades.data[params.cascade].to_cell;

	ivec3 probe_cell;
	probe_cell.x = pos.x % int(params.probe_axis_size);
	probe_cell.y = pos.y;
	probe_cell.z = pos.x / int(params.probe_axis_size);

	vec3 probe_pos = cascades.data[params.cascade].offset + vec3(probe_cell) * probe_cell_size;
	vec3 pos_to_uvw = 1.0 / params.grid_size;

	for (uint i = 0; i < SH_SIZE * 3; i++) {
		sh_accum[probe_index].c[i] = 0.0;
	}

	// quickly ensure each probe has a different "offset" for the vogel function, based on integer world position
	uvec3 h3 = hash3(uvec3(params.world_offset + probe_cell));
	float offset = hashf3(vec3(h3 & uvec3(0xFFFFF)));

	//for a more homogeneous hemisphere, alternate based on history frames
	uint ray_offset = params.history_index;
	uint ray_mult = params.history_size;
	uint ray_total = ray_mult * params.ray_count;

	// BBLight: a probe that sits inside geometry (the middle of a thin wall) has no view of anything. Its rays would start in the solid and take
	// whatever the voxel there stores (the light of the wall's far face, or nothing, depending on rounding of the filtered field), so it
	// would leak the light of the other side of the wall into the probe interpolation. Such a probe stays dark, on every machine alike.
	bool buried = false;
	if ((params.bblight_flags & 1u) != 0u) {
		vec3 probe_uvw = (probe_pos - cascades.data[params.cascade].offset) * cascades.data[params.cascade].to_cell * pos_to_uvw;
		buried = SDF_TEX(params.cascade, probe_uvw).r * 255.0 - 1.0 < 0.0;
	}

#ifdef BBLIGHT_RT
	bblight_rt_area_scale = (params.bblight_flags & 512u) != 0u ? 1.0 / 6.2831853 : 0.5;
#endif
	for (uint i = 0; i < params.ray_count && !buried; i++) {
		vec3 ray_dir = vogel_hemisphere(ray_offset + i * ray_mult, ray_total, offset);
#ifdef BBLIGHT_RT
		bblight_rt_light_rand = vec2(hashf3(vec3(probe_cell) + vec3(float(i), float(params.history_index), 1.0)), hashf3(vec3(probe_cell.zxy) + vec3(float(i) * 1.7, float(params.history_index) * 3.1, 7.0)));
#endif
		ray_dir.y *= params.y_mult;
		ray_dir = normalize(ray_dir);

		//needs to be visible
		vec3 ray_pos = probe_pos;
		vec3 inv_dir = 1.0 / ray_dir;

		bool hit = false;
		uint hit_cascade;

		uint bb = (params.bblight_flags & 1u) != 0u ? params.bblight_flags : 0u;
		float hit_distance = (bb & 64u) != 0u ? 1.0 : ((bb & 2u) != 0u ? 0.5 : 0.05);
		float step_scale = (bb & 4u) != 0u ? 0.5 : 1.0;
		float hit_facing = 0.0;

		float bias = params.ray_bias;
		vec3 abs_ray_dir = abs(ray_dir);
		ray_pos += ray_dir * 1.0 / max(abs_ray_dir.x, max(abs_ray_dir.y, abs_ray_dir.z)) * bias / cascades.data[params.cascade].to_cell;
		vec3 uvw;
#ifdef BBLIGHT_RT
		vec3 rt_hit_normal = vec3(0.0, 1.0, 0.0);
		bool rt_any_hit = false;
		vec3 rt_hit_world = vec3(0.0);
		vec3 rt_hit_normal_world = vec3(0.0, 1.0, 0.0);
		uint rt_geometry = 0u;
		uint rt_primitive = 0u;
		vec2 rt_bary = vec2(0.0);
		{
			// Furthest the ray can see: the bounds of the outermost cascade (the SDF path also stops there and reads the sky).
			uint last = params.max_cascades - 1u;
			vec3 lpos = (ray_pos - cascades.data[last].offset) * cascades.data[last].to_cell;
			float t_end = 0.0;
			if (all(greaterThanEqual(lpos, vec3(0.0))) && all(lessThan(lpos, params.grid_size))) {
				vec3 lt0 = -lpos * inv_dir;
				vec3 lt1 = (params.grid_size - lpos) * inv_dir;
				vec3 ltmax = max(lt0, lt1);
				t_end = min(ltmax.x, min(ltmax.y, ltmax.z)) / cascades.data[last].to_cell;
			}

			// The cascades live in a space stretched along y (y_mult), the scene acceleration structure in world space.
			float ym = params.y_mult;
			vec3 w_origin = vec3(ray_pos.x, ray_pos.y / ym, ray_pos.z);
			vec3 w_dir = normalize(vec3(ray_dir.x, ray_dir.y / ym, ray_dir.z));
			vec3 g_end = ray_pos + ray_dir * t_end;
			float t_w_end = length(vec3(g_end.x, g_end.y / ym, g_end.z) - w_origin);

			rayQueryEXT rq;
			rayQueryInitializeEXT(rq, tlas, gl_RayFlagsOpaqueEXT, 0xFF, w_origin, 0.0, w_dir, max(t_w_end, 0.001));
			while (rayQueryProceedEXT(rq)) {
			}
			if (rayQueryGetIntersectionTypeEXT(rq, true) != gl_RayQueryCommittedIntersectionNoneEXT) {
				rt_any_hit = true;
				float t_hit = rayQueryGetIntersectionTEXT(rq, true);
				vec3 hit_w = w_origin + w_dir * t_hit;
				vec3 hit_pos = vec3(hit_w.x, hit_w.y * ym, hit_w.z);

				// Geometric normal of the triangle, turned to the ray.
				rt_geometry = RT_RQ_GEOMETRY_IDX(rq, true);
				rt_primitive = uint(rayQueryGetIntersectionPrimitiveIndexEXT(rq, true));
				rt_bary = rayQueryGetIntersectionBarycentricsEXT(rq, true);
				rt_hit_world = hit_w;
				GeometryData geom = geometries[rt_geometry];
				uint i0, i1, i2;
				get_triangle_indices_ex(geom, uint(rayQueryGetIntersectionPrimitiveIndexEXT(rq, true)), i0, i1, i2);
				FloatBuffer vb = FloatBuffer(geom.vertex_address);
				uint stride_floats = geom.position_stride >> 2;
				vec3 p0 = vec3(vb.v[i0 * stride_floats], vb.v[i0 * stride_floats + 1u], vb.v[i0 * stride_floats + 2u]);
				vec3 p1 = vec3(vb.v[i1 * stride_floats], vb.v[i1 * stride_floats + 1u], vb.v[i1 * stride_floats + 2u]);
				vec3 p2 = vec3(vb.v[i2 * stride_floats], vb.v[i2 * stride_floats + 1u], vb.v[i2 * stride_floats + 2u]);
				vec3 ng = cross(p1 - p0, p2 - p0);
				ng = dot(ng, ng) > 1e-30 ? normalize(ng * mat3(rayQueryGetIntersectionWorldToObjectEXT(rq, true))) : -ray_dir;
				ng = dot(ng, w_dir) > 0.0 ? -ng : ng;
				rt_hit_normal_world = ng;
				rt_hit_normal = normalize(vec3(ng.x, ng.y / ym, ng.z)); // Normals change with the inverse transpose of the stretch.

				// The light cache of the finest cascade (not finer than the probe's own) that holds the hit, read a little inside the surface.
				for (uint j = params.cascade; j < params.max_cascades; j++) {
					vec3 sample_pos = (hit_pos - rt_hit_normal * (RT_HIT_OFFSET / cascades.data[j].to_cell) - cascades.data[j].offset) * cascades.data[j].to_cell;
					if (all(greaterThanEqual(sample_pos, vec3(1.0))) && all(lessThan(sample_pos, params.grid_size - 1.0))) {
						hit = true;
						hit_cascade = j;
						uvw = sample_pos * pos_to_uvw;
						break;
					}
				}
			}
		}
#else
		for (uint j = params.cascade; j < params.max_cascades; j++) {
			//convert to local bounds
			vec3 pos = ray_pos - cascades.data[j].offset;
			pos *= cascades.data[j].to_cell;

			if (any(lessThan(pos, vec3(0.0))) || any(greaterThanEqual(pos, params.grid_size))) {
				continue; //already past bounds for this cascade, goto next
			}

			//find maximum advance distance (until reaching bounds)
			vec3 t0 = -pos * inv_dir;
			vec3 t1 = (params.grid_size - pos) * inv_dir;
			vec3 tmax = max(t0, t1);
			float max_advance = min(tmax.x, min(tmax.y, tmax.z));

			float advance = 0.0;

			while (advance < max_advance) {
				//read how much to advance from SDF
				uvw = (pos + ray_dir * advance) * pos_to_uvw;

				float distance = SDF_TEX(j, uvw).r * 255.0 - 1.0;
				if (distance < hit_distance) {
					//consider hit
					hit = true;
					break;
				}

				advance += distance * step_scale;
			}

			if (hit) {
				hit_cascade = j;
				break;
			}

			//change ray origin to collision with bounds
			pos += ray_dir * max_advance;
			pos /= cascades.data[j].to_cell;
			pos += cascades.data[j].offset;
			ray_pos = pos;
		}
#endif // BBLIGHT_RT

		vec4 light;
		if (hit) {
			//avoid reading different texture from different threads
			for (uint j = params.cascade; j < params.max_cascades; j++) {
				if (j == hit_cascade) {
					const float EPSILON = 0.001;
#ifdef BBLIGHT_RT
					vec3 hit_normal = rt_hit_normal;
#else
					vec3 hit_gradient = (vec3(
							SDF_TEX(hit_cascade, uvw + vec3(EPSILON, 0.0, 0.0)).r - SDF_TEX(hit_cascade, uvw - vec3(EPSILON, 0.0, 0.0)).r,
							SDF_TEX(hit_cascade, uvw + vec3(0.0, EPSILON, 0.0)).r - SDF_TEX(hit_cascade, uvw - vec3(0.0, EPSILON, 0.0)).r,
							SDF_TEX(hit_cascade, uvw + vec3(0.0, 0.0, EPSILON)).r - SDF_TEX(hit_cascade, uvw - vec3(0.0, 0.0, EPSILON)).r));
					vec3 hit_normal = normalize(hit_gradient);
					if ((bb & 8u) != 0u) {
						// In a thin wall the field is flat: no direction (normalize() of nothing is undefined), or the one of the far face. The face
						// that counts is the one that looks at the ray.
						hit_normal = dot(hit_gradient, hit_gradient) > 1e-12 ? hit_normal : -ray_dir;
						hit_normal = dot(hit_normal, ray_dir) > 0.0 ? -hit_normal : hit_normal;
					}
#endif
					hit_facing = dot(hit_normal, ray_dir);

					vec3 hit_light = LIGHT_TEX(hit_cascade, uvw).rgb;
					vec4 aniso0 = ANISO0_TEX(hit_cascade, uvw);
					vec3 hit_aniso0 = aniso0.rgb;
					vec3 hit_aniso1 = vec3(aniso0.a, ANISO1_TEX(hit_cascade, uvw).rg);

					//one liner magic
					light.rgb = hit_light * (dot(max(vec3(0.0), (hit_normal * hit_aniso0)), vec3(1.0)) + dot(max(vec3(0.0), (-hit_normal * hit_aniso1)), vec3(1.0)));
					if ((bb & 32u) != 0u) {
						light.rgb = hit_light;
					}
#ifdef BBLIGHT_RT
					if ((bb & 256u) != 0u) {
						// Direct shading of the hit: albedo of the surface times the light of the lights of SDFGI (see bblight_rt_direct_light).
						vec3 albedo;
						vec3 emission;
						bblight_rt_surface(rt_geometry, rt_primitive, rt_bary, albedo, emission);
						float cell_world = 1.0 / cascades.data[hit_cascade].to_cell;
						light.rgb = albedo * bblight_rt_direct_light(rt_hit_world, rt_hit_normal_world, uint(params.scroll.z), params.y_mult, 0.05 * cell_world) + emission;
						if (params.scroll.y > 0) {
							// Bounce light from last frame's probes, with the same albedo feedback as the light cache (params.scroll.y = bounce feedback x 1000).
							float fb = float(params.scroll.y) * 0.001;
							vec3 feedback = fb < 1.0 ? albedo * fb : mix(albedo, vec3(1.0), fb - 1.0);
							vec3 hit_grid = (vec3(rt_hit_world.x, rt_hit_world.y * params.y_mult, rt_hit_world.z) + rt_hit_normal * (0.5 / cascades.data[hit_cascade].to_cell) - cascades.data[hit_cascade].offset) * cascades.data[hit_cascade].to_cell;
							light.rgb += feedback * bblight_rt_bounce(hit_cascade, hit_grid, rt_hit_normal, rt_hit_world + rt_hit_normal_world * (0.05 * cell_world), params.y_mult);
						}
					}
#endif
					light.a = 1.0;
				}
			}

		} else if (bool(params.sky_flags & SKY_FLAGS_MODE_SKY)) {
			// Reconstruct sky orientation as quaternion and rotate ray_dir before sampling.
			float sky_sign = bool(params.sky_flags & SKY_FLAGS_ORIENTATION_SIGN) ? 1.0 : -1.0;
			vec4 sky_quat = vec4(params.sky_color_or_orientation, sky_sign * sqrt(1.0 - dot(params.sky_color_or_orientation, params.sky_color_or_orientation)));
			vec3 sky_dir = cross(sky_quat.xyz, ray_dir);
			sky_dir = ray_dir + ((sky_dir * sky_quat.w) + cross(sky_quat.xyz, sky_dir)) * 2.0;
#ifdef USE_RADIANCE_OCTMAP_ARRAY
			light.rgb = textureLod(sampler2DArray(sky_irradiance, linear_sampler_mipmaps), vec3(vec3_to_oct_with_border(sky_dir, params.sky_irradiance_border_size), 0.0), 2.0).rgb; // Use second mipmap because we don't usually throw a lot of rays, so this compensates.
#else
			light.rgb = textureLod(sampler2D(sky_irradiance, linear_sampler_mipmaps), vec3_to_oct_with_border(sky_dir, params.sky_irradiance_border_size), 2.0).rgb; // Use second mipmap because we don't usually throw a lot of rays, so this compensates.
#endif
			light.rgb *= params.sky_energy;
			light.a = 0.0;

		} else if (bool(params.sky_flags & SKY_FLAGS_MODE_COLOR)) {
			light.rgb = params.sky_color_or_orientation;
			light.rgb *= params.sky_energy;
			light.a = 0.0;
		} else {
			light = vec4(0, 0, 0, 0);
		}

		if ((bb & 16u) != 0u) {
			light.rgb = hit ? vec3(0.0, hit_facing < 0.0 ? 1.0 : 0.0, hit_facing < 0.0 ? 0.0 : 1.0) : vec3(1.0, 0.0, 0.0);
#ifdef BBLIGHT_RT
			if (!hit) {
				light.rgb = rt_any_hit ? vec3(1.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
			}
#endif
		}

		vec3 ray_dir2 = ray_dir * ray_dir;

#define SH_ACCUM(m_idx, m_value) \
	{ \
		vec3 l = light.rgb * (m_value); \
		sh_accum[probe_index].c[m_idx * 3 + 0] += l.r; \
		sh_accum[probe_index].c[m_idx * 3 + 1] += l.g; \
		sh_accum[probe_index].c[m_idx * 3 + 2] += l.b; \
	}
		SH_ACCUM(0, 0.282095); //l0
		SH_ACCUM(1, 0.488603 * ray_dir.y); //l1n1
		SH_ACCUM(2, 0.488603 * ray_dir.z); //l1n0
		SH_ACCUM(3, 0.488603 * ray_dir.x); //l1p1
		SH_ACCUM(4, 1.092548 * ray_dir.x * ray_dir.y); //l2n2
		SH_ACCUM(5, 1.092548 * ray_dir.y * ray_dir.z); //l2n1
		SH_ACCUM(6, 0.315392 * (3.0 * ray_dir2.z - 1.0)); //l20
		SH_ACCUM(7, 1.092548 * ray_dir.x * ray_dir.z); //l2p1
		SH_ACCUM(8, 0.546274 * (ray_dir2.x - ray_dir2.y)); //l2p2
#if (SH_SIZE == 16)
		SH_ACCUM(9, 0.590043 * ray_dir.y * (3.0f * ray_dir2.x - ray_dir2.y));
		SH_ACCUM(10, 2.890611 * ray_dir.y * ray_dir.x * ray_dir.z);
		SH_ACCUM(11, 0.646360 * ray_dir.y * (-1.0f + 5.0f * ray_dir2.z));
		SH_ACCUM(12, 0.373176 * (5.0f * ray_dir2.z * ray_dir.z - 3.0f * ray_dir.z));
		SH_ACCUM(13, 0.457045 * ray_dir.x * (-1.0f + 5.0f * ray_dir2.z));
		SH_ACCUM(14, 1.445305 * (ray_dir2.x - ray_dir2.y) * ray_dir.z);
		SH_ACCUM(15, 0.590043 * ray_dir.x * (ray_dir2.x - 3.0f * ray_dir2.y));

#endif
	}

	for (uint i = 0; i < SH_SIZE; i++) {
		// store in history texture
		ivec3 prev_pos = ivec3(pos.x, pos.y * SH_SIZE + i, int(params.history_index));
		ivec2 average_pos = prev_pos.xy;

		vec4 value = vec4(sh_accum[probe_index].c[i * 3 + 0], sh_accum[probe_index].c[i * 3 + 1], sh_accum[probe_index].c[i * 3 + 2], 1.0) * 4.0 / float(params.ray_count);

		ivec4 ivalue = clamp(ivec4(value * float(1 << HISTORY_BITS)), -32768, 32767); //clamp to 16 bits, so higher values don't break average

		ivec4 prev_value = imageLoad(lightprobe_history_texture, prev_pos);
		ivec4 average = imageLoad(lightprobe_average_texture, average_pos);

		average -= prev_value;
		average += ivalue;

		imageStore(lightprobe_history_texture, prev_pos, ivalue);
		imageStore(lightprobe_average_texture, average_pos, average);

		if (params.store_ambient_texture && i == 0) {
			ivec3 ambient_pos = ivec3(pos, int(params.cascade));
			vec4 ambient_light = (vec4(average) / float(params.history_size)) / float(1 << HISTORY_BITS);
			ambient_light *= 0.88622; // SHL0
			imageStore(lightprobe_ambient_texture, ambient_pos, ambient_light);
		}
	}
#endif // MODE PROCESS

#ifdef MODE_STORE

	// converting to octahedral in this step is required because
	// octahedral is much faster to read from the screen than spherical harmonics,
	// despite the very slight quality loss

	ivec2 sh_pos = (pos / OCT_SIZE) * ivec2(1, SH_SIZE);
	ivec2 oct_pos = (pos / OCT_SIZE) * (OCT_SIZE + 2) + ivec2(1);
	ivec2 local_pos = pos % OCT_SIZE;

	//compute the octahedral normal for this texel
	vec3 normal = octahedron_encode(vec2(local_pos) / float(OCT_SIZE));

	// read the spherical harmonic

	vec3 normal2 = normal * normal;
	float c[SH_SIZE] = float[](

			0.282095, //l0
			0.488603 * normal.y, //l1n1
			0.488603 * normal.z, //l1n0
			0.488603 * normal.x, //l1p1
			1.092548 * normal.x * normal.y, //l2n2
			1.092548 * normal.y * normal.z, //l2n1
			0.315392 * (3.0 * normal2.z - 1.0), //l20
			1.092548 * normal.x * normal.z, //l2p1
			0.546274 * (normal2.x - normal2.y) //l2p2
#if (SH_SIZE == 16)
			,
			0.590043 * normal.y * (3.0f * normal2.x - normal2.y),
			2.890611 * normal.y * normal.x * normal.z,
			0.646360 * normal.y * (-1.0f + 5.0f * normal2.z),
			0.373176 * (5.0f * normal2.z * normal.z - 3.0f * normal.z),
			0.457045 * normal.x * (-1.0f + 5.0f * normal2.z),
			1.445305 * (normal2.x - normal2.y) * normal.z,
			0.590043 * normal.x * (normal2.x - 3.0f * normal2.y)

#endif
	);

	const float l_mult[SH_SIZE] = float[](
			1.0,
			2.0 / 3.0,
			2.0 / 3.0,
			2.0 / 3.0,
			1.0 / 4.0,
			1.0 / 4.0,
			1.0 / 4.0,
			1.0 / 4.0,
			1.0 / 4.0
#if (SH_SIZE == 16)
			, // l4 does not contribute to irradiance
			0.0,
			0.0,
			0.0,
			0.0,
			0.0,
			0.0,
			0.0
#endif
	);

	vec3 irradiance = vec3(0.0);
	vec3 radiance = vec3(0.0);

	for (uint i = 0; i < SH_SIZE; i++) {
		// store in history texture
		ivec2 average_pos = sh_pos + ivec2(0, i);
		ivec4 average = imageLoad(lightprobe_average_texture, average_pos);

		vec4 sh = (vec4(average) / float(params.history_size)) / float(1 << HISTORY_BITS);

		vec3 m = sh.rgb * c[i] * 4.0;

		irradiance += m * l_mult[i];
		radiance += m;
	}

	//encode RGBE9995 for the final texture

	uint irradiance_rgbe = rgbe_encode(irradiance);
	uint radiance_rgbe = rgbe_encode(radiance);

	//store in octahedral map

	ivec3 texture_pos = ivec3(oct_pos, int(params.cascade));
	ivec3 copy_to[4] = ivec3[](ivec3(-2, -2, -2), ivec3(-2, -2, -2), ivec3(-2, -2, -2), ivec3(-2, -2, -2));
	copy_to[0] = texture_pos + ivec3(local_pos, 0);

	if (local_pos == ivec2(0, 0)) {
		copy_to[1] = texture_pos + ivec3(OCT_SIZE - 1, -1, 0);
		copy_to[2] = texture_pos + ivec3(-1, OCT_SIZE - 1, 0);
		copy_to[3] = texture_pos + ivec3(OCT_SIZE, OCT_SIZE, 0);
	} else if (local_pos == ivec2(OCT_SIZE - 1, 0)) {
		copy_to[1] = texture_pos + ivec3(0, -1, 0);
		copy_to[2] = texture_pos + ivec3(OCT_SIZE, OCT_SIZE - 1, 0);
		copy_to[3] = texture_pos + ivec3(-1, OCT_SIZE, 0);
	} else if (local_pos == ivec2(0, OCT_SIZE - 1)) {
		copy_to[1] = texture_pos + ivec3(-1, 0, 0);
		copy_to[2] = texture_pos + ivec3(OCT_SIZE - 1, OCT_SIZE, 0);
		copy_to[3] = texture_pos + ivec3(OCT_SIZE, -1, 0);
	} else if (local_pos == ivec2(OCT_SIZE - 1, OCT_SIZE - 1)) {
		copy_to[1] = texture_pos + ivec3(0, OCT_SIZE, 0);
		copy_to[2] = texture_pos + ivec3(OCT_SIZE, 0, 0);
		copy_to[3] = texture_pos + ivec3(-1, -1, 0);
	} else if (local_pos.y == 0) {
		copy_to[1] = texture_pos + ivec3(OCT_SIZE - local_pos.x - 1, local_pos.y - 1, 0);
	} else if (local_pos.x == 0) {
		copy_to[1] = texture_pos + ivec3(local_pos.x - 1, OCT_SIZE - local_pos.y - 1, 0);
	} else if (local_pos.y == OCT_SIZE - 1) {
		copy_to[1] = texture_pos + ivec3(OCT_SIZE - local_pos.x - 1, local_pos.y + 1, 0);
	} else if (local_pos.x == OCT_SIZE - 1) {
		copy_to[1] = texture_pos + ivec3(local_pos.x + 1, OCT_SIZE - local_pos.y - 1, 0);
	}

	for (int i = 0; i < 4; i++) {
		if (copy_to[i] == ivec3(-2, -2, -2)) {
			continue;
		}
		imageStore(lightprobe_texture_data, copy_to[i], uvec4(irradiance_rgbe));
		imageStore(lightprobe_texture_data, copy_to[i] + ivec3(0, 0, int(params.max_cascades)), uvec4(radiance_rgbe));
	}

#endif

#ifdef MODE_SCROLL

	ivec3 probe_cell;
	probe_cell.x = pos.x % int(params.probe_axis_size);
	probe_cell.y = pos.y;
	probe_cell.z = pos.x / int(params.probe_axis_size);

	ivec3 read_probe = probe_cell - params.scroll;

	if (all(greaterThanEqual(read_probe, ivec3(0))) && all(lessThan(read_probe, ivec3(params.probe_axis_size)))) {
		// can scroll
		ivec2 tex_pos;
		tex_pos = read_probe.xy;
		tex_pos.x += read_probe.z * int(params.probe_axis_size);

		//scroll
		for (uint j = 0; j < params.history_size; j++) {
			for (int i = 0; i < SH_SIZE; i++) {
				// copy from history texture
				ivec3 src_pos = ivec3(tex_pos.x, tex_pos.y * SH_SIZE + i, int(j));
				ivec3 dst_pos = ivec3(pos.x, pos.y * SH_SIZE + i, int(j));
				ivec4 value = imageLoad(lightprobe_history_texture, src_pos);
				imageStore(lightprobe_history_scroll_texture, dst_pos, value);
			}
		}

		for (int i = 0; i < SH_SIZE; i++) {
			// copy from average texture
			ivec2 src_pos = ivec2(tex_pos.x, tex_pos.y * SH_SIZE + i);
			ivec2 dst_pos = ivec2(pos.x, pos.y * SH_SIZE + i);
			ivec4 value = imageLoad(lightprobe_average_texture, src_pos);
			imageStore(lightprobe_average_scroll_texture, dst_pos, value);
		}
	} else if (params.cascade < params.max_cascades - 1) {
		//can't scroll, must look for position in parent cascade

		//to global coords
		float cell_to_probe = float(params.grid_size.x / float(params.probe_axis_size - 1));

		float probe_cell_size = cell_to_probe / cascades.data[params.cascade].to_cell;
		vec3 probe_pos = cascades.data[params.cascade].offset + vec3(probe_cell) * probe_cell_size;

		//to parent local coords
		float probe_cell_size_next = cell_to_probe / cascades.data[params.cascade + 1].to_cell;
		probe_pos -= cascades.data[params.cascade + 1].offset;
		probe_pos /= probe_cell_size_next;

		ivec3 probe_posi = ivec3(probe_pos);
		//add up all light, no need to use occlusion here, since occlusion will do its work afterwards

		vec4 average_light[SH_SIZE] = vec4[](vec4(0), vec4(0), vec4(0), vec4(0), vec4(0), vec4(0), vec4(0), vec4(0), vec4(0)
#if (SH_SIZE == 16)
																															 ,
				vec4(0), vec4(0), vec4(0), vec4(0), vec4(0), vec4(0), vec4(0)
#endif
		);
		float total_weight = 0.0;

		for (int i = 0; i < 8; i++) {
			ivec3 offset = probe_posi + ((ivec3(i) >> ivec3(0, 1, 2)) & ivec3(1, 1, 1));

			vec3 trilinear = vec3(1.0) - abs(probe_pos - vec3(offset));
			float weight = trilinear.x * trilinear.y * trilinear.z;

			ivec2 tex_pos;
			tex_pos = offset.xy;
			tex_pos.x += offset.z * int(params.probe_axis_size);

			for (int j = 0; j < SH_SIZE; j++) {
				// copy from history texture
				ivec2 src_pos = ivec2(tex_pos.x, tex_pos.y * SH_SIZE + j);
				ivec4 average = imageLoad(lightprobe_average_parent_texture, src_pos);
				vec4 value = (vec4(average) / float(params.history_size)) / float(1 << HISTORY_BITS);
				average_light[j] += value * weight;
			}

			total_weight += weight;
		}

		if (total_weight > 0.0) {
			total_weight = 1.0 / total_weight;
		}
		//store the averaged values everywhere

		for (int i = 0; i < SH_SIZE; i++) {
			ivec4 ivalue = clamp(ivec4(average_light[i] * total_weight * float(1 << HISTORY_BITS)), ivec4(-32768), ivec4(32767)); //clamp to 16 bits, so higher values don't break average
			// copy from history texture
			ivec3 dst_pos = ivec3(pos.x, pos.y * SH_SIZE + i, 0);
			for (uint j = 0; j < params.history_size; j++) {
				dst_pos.z = int(j);
				imageStore(lightprobe_history_scroll_texture, dst_pos, ivalue);
			}

			ivalue *= int(params.history_size); //average needs to have all history added up
			imageStore(lightprobe_average_scroll_texture, dst_pos.xy, ivalue);
		}

	} else {
		//scroll at the edge of the highest cascade, just copy what is there,
		//since its the closest we have anyway

		for (uint j = 0; j < params.history_size; j++) {
			ivec2 tex_pos;
			tex_pos = probe_cell.xy;
			tex_pos.x += probe_cell.z * int(params.probe_axis_size);

			for (int i = 0; i < SH_SIZE; i++) {
				// copy from history texture
				ivec3 src_pos = ivec3(tex_pos.x, tex_pos.y * SH_SIZE + i, int(j));
				ivec3 dst_pos = ivec3(pos.x, pos.y * SH_SIZE + i, int(j));
				ivec4 value = imageLoad(lightprobe_history_texture, dst_pos);
				imageStore(lightprobe_history_scroll_texture, dst_pos, value);
			}
		}

		for (int i = 0; i < SH_SIZE; i++) {
			// copy from average texture
			ivec2 spos = ivec2(pos.x, pos.y * SH_SIZE + i);
			ivec4 average = imageLoad(lightprobe_average_texture, spos);
			imageStore(lightprobe_average_scroll_texture, spos, average);
		}
	}

#endif

#ifdef MODE_SCROLL_STORE

	//do not update probe texture, as these will be updated later

	for (uint j = 0; j < params.history_size; j++) {
		for (int i = 0; i < SH_SIZE; i++) {
			// copy from history texture
			ivec3 spos = ivec3(pos.x, pos.y * SH_SIZE + i, int(j));
			ivec4 value = imageLoad(lightprobe_history_scroll_texture, spos);
			imageStore(lightprobe_history_texture, spos, value);
		}
	}

	for (int i = 0; i < SH_SIZE; i++) {
		// copy from average texture
		ivec2 spos = ivec2(pos.x, pos.y * SH_SIZE + i);
		ivec4 average = imageLoad(lightprobe_average_scroll_texture, spos);
		imageStore(lightprobe_average_texture, spos, average);
	}

#endif
}
#endif // MODE_RAYLOG
