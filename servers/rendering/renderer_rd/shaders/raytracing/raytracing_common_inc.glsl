// Shared defines and common bindings for all RT shader stages.
// Include AFTER raytracing_inc.glsl and scene_data_inc.glsl.
// The includer must set exactly one of RT_STAGE_{RAYGEN,MISS,CLOSEST_HIT,ANY_HIT,INTERSECTION}.

// Specialization constant (bits 0-25: flags, 26-27: sample mode, 28-31: bounces).
layout(constant_id = 0) const uint RT_FLAGS = 0u;

#define SHADER_IS_SRGB false

#define RT_FLAG_DLSS_RR_ENABLED (1u << 1)
#define RT_FLAG_FOG_ENABLED (1u << 2)
#define RT_FLAG_DEPTH_COMPOSITE_ENABLED (1u << 5)
#define RT_FLAG_VOLUMETRIC_FOG_ENABLED (1u << 7)

// Unified TLAS masks: bit 0 = opaque camera lane, bit 1 = transparent camera
// lane, bits 2-7 = shadow-caster groups.
#define RT_VIS_MASK 0x01u
#define RT_TMASK_TRANSPARENT 0x02u
#define RT_SHADOW_GROUPS_MASK 0xFCu

// Sample mode: 0/1/2 = 1/2/4 samples (compile-time), 3 = dynamic (RT_PARAM_SAMPLE_COUNT).
#define RT_SAMPLE_MODE_SHIFT 26u
#define RT_SAMPLE_MODE_MASK 0x3u
#define RT_SAMPLE_MODE_DYNAMIC 3u
#define RT_GET_SAMPLE_MODE() ((RT_FLAGS >> RT_SAMPLE_MODE_SHIFT) & RT_SAMPLE_MODE_MASK)
#define RT_GET_SAMPLE_COUNT() (RT_GET_SAMPLE_MODE() == RT_SAMPLE_MODE_DYNAMIC \
				? max(1u, uint(get_rt_param(RT_PARAM_SAMPLE_COUNT)))          \
				: (1u << RT_GET_SAMPLE_MODE()))

#define RT_MAX_BOUNCES_SHIFT 28u
#define RT_MAX_BOUNCES_MASK 0xFu
#define RT_GET_MAX_BOUNCES() ((RT_FLAGS >> RT_MAX_BOUNCES_SHIFT) & RT_MAX_BOUNCES_MASK)

// Cull back faces by default; double-sided instances override via CULL_DISABLE flag.
#define RT_RAY_FLAGS gl_RayFlagsCullBackFacingTrianglesEXT

layout(set = 0, binding = 2, std140) uniform SceneDataBlock {
	SceneData data;
	SceneData prev_data;
}
scene_data_block;

layout(set = 0, binding = 14, std430) readonly buffer GlobalShaderUniformData {
	vec4 data[256];
}
global_shader_uniforms;

// Octahedral radiance-map UV (with border) for a world-space direction.
vec2 rt_sky_oct_uv(vec3 p_world_dir) {
	mat3 world_to_sky = scene_data_block.data.radiance_inverse_xform * mat3(scene_data_block.data.inv_view_matrix);
	vec2 border = vec2(scene_data_block.data.radiance_border_size,
			1.0 - scene_data_block.data.radiance_border_size * 2.0);
	return vec3_to_oct_with_border(world_to_sky * p_world_dir, border);
}

#ifndef RT_STAGE_ANY_HIT

layout(set = 0, binding = 6, std140) uniform RaytracingParams {
	vec4 rt_params[RT_PARAM_COUNT / 4];
	mat4 prev_vp_unjittered;
	mat4 curr_vp_unjittered;
};

float get_rt_param(uint idx) {
	return rt_params[idx >> 2u][idx & 3u];
}

// Project a world-space point to UV through an unjittered VP.
vec2 project_uv(vec3 world_pos, mat4 vp) {
	vec4 clip = vp * vec4(world_pos, 1.0);
	return clip.xy / clip.w * 0.5 + 0.5;
}

// Uses unjittered VP matrices matching the raster motion_vectors_store convention.
vec2 rt_motion_vector(vec3 p_pos, vec3 p_prev_pos) {
	return project_uv(p_prev_pos, prev_vp_unjittered) - project_uv(p_pos, curr_vp_unjittered);
}

float rt_ndc_depth(vec3 p_world_pos) {
	mat4 view_mat = transpose(mat4(scene_data_block.data.view_matrix[0],
			scene_data_block.data.view_matrix[1],
			scene_data_block.data.view_matrix[2],
			vec4(0.0, 0.0, 0.0, 1.0)));
	vec4 clip_pos = scene_data_block.data.projection_matrix * vec4((view_mat * vec4(p_world_pos, 1.0)).xyz, 1.0);
	return clip_pos.z / clip_pos.w;
}

#ifdef RT_RADIANCE_CACHE
// World-space radiance cache: a hash grid of cells of RT_RC_CELL_SIZE metres. Two buffers (bindings 44, 45), one per frame
// parity: a frame adds to the buffer of its parity (cleared at the start of the frame) and reads the other one, which holds
// the complete previous frame. RT_RC_CELL_COUNT (power of two) must match RC_CELL_COUNT in render_raytracing.cpp.
// A cell is two uvec4: [2i] = (key, sample count, 0, 0), [2i + 1] = (r, g, b, 0) as sums in 1/RT_RC_FIXED units.
#define RT_RC_CELL_SIZE 0.5
#define RT_RC_CELL_COUNT 524288u
#define RT_RC_FIXED 256.0
#define RT_RC_MAX_RADIANCE 8.0 // one sample is clamped to this, so a cell can take about 2 million samples per frame.
layout(set = 0, binding = 44, std430) buffer RTRadianceCache0 {
	uvec4 rt_rc_cells_0[];
};
layout(set = 0, binding = 45, std430) buffer RTRadianceCache1 {
	uvec4 rt_rc_cells_1[];
};

// The position a surface point is filed under: pushed a tenth of a cell out along its geometric normal. Floors and walls often
// lie exactly on a cell boundary (y = 0), where a rounding error would move a point between two cells from one query to the next.
vec3 rt_rc_pos(vec3 p_world_pos, vec3 p_geometry_normal) {
	return p_world_pos + p_geometry_normal * (0.1 * RT_RC_CELL_SIZE);
}

ivec3 rt_rc_cell(vec3 p_world_pos) {
	return ivec3(floor(p_world_pos / RT_RC_CELL_SIZE));
}

uint rt_rc_hash(ivec3 p_cell) {
	uvec3 c = uvec3(p_cell);
	uint h = c.x * 0x8da6b343u ^ c.y * 0xd8163841u ^ c.z * 0xcb1ab31fu;
	h ^= h >> 16u;
	h *= 0x7feb352du;
	h ^= h >> 15u;
	h *= 0x846ca68bu;
	h ^= h >> 16u;
	return h;
}

uint rt_rc_index(ivec3 p_cell) {
	return rt_rc_hash(p_cell) & (RT_RC_CELL_COUNT - 1u);
}

// Non-zero key that tells two cells with the same index apart (a different mix of the cell, not the index bits).
uint rt_rc_key(ivec3 p_cell) {
	return (rt_rc_hash(p_cell + ivec3(7919, 104729, 1299709)) >> 1u) | 1u;
}

bool rt_rc_write_parity() {
	return get_rt_param(RT_PARAM_LIGHT_REUSE_PARITY) > 0.5;
}

#define RT_RC_PROBES 8u // slots tried per cell: the index, then the next ones (linear probing)

// Adds one radiance sample to the cell of p_world_pos in this frame's buffer. A cell takes the first slot of its probe
// sequence that is free or already has its key; a cell that finds RT_RC_PROBES slots taken by other keys is skipped.
void rt_rc_insert(vec3 p_world_pos, vec3 p_radiance) {
	if (any(isnan(p_radiance)) || any(isinf(p_radiance))) {
		return;
	}
	ivec3 cell = rt_rc_cell(p_world_pos);
	uint index = rt_rc_index(cell);
	uint key = rt_rc_key(cell);
	uvec3 fixed_rgb = uvec3(clamp(p_radiance, vec3(0.0), vec3(RT_RC_MAX_RADIANCE)) * RT_RC_FIXED);
	bool parity = rt_rc_write_parity();
	for (uint probe = 0u; probe < RT_RC_PROBES; probe++) {
		uint i = (index + probe) & (RT_RC_CELL_COUNT - 1u);
		if (parity) {
			uint old = atomicCompSwap(rt_rc_cells_1[2u * i].x, 0u, key);
			if (old != 0u && old != key) {
				continue;
			}
			atomicAdd(rt_rc_cells_1[2u * i].y, 1u);
			atomicAdd(rt_rc_cells_1[2u * i + 1u].x, fixed_rgb.x);
			atomicAdd(rt_rc_cells_1[2u * i + 1u].y, fixed_rgb.y);
			atomicAdd(rt_rc_cells_1[2u * i + 1u].z, fixed_rgb.z);
		} else {
			uint old = atomicCompSwap(rt_rc_cells_0[2u * i].x, 0u, key);
			if (old != 0u && old != key) {
				continue;
			}
			atomicAdd(rt_rc_cells_0[2u * i].y, 1u);
			atomicAdd(rt_rc_cells_0[2u * i + 1u].x, fixed_rgb.x);
			atomicAdd(rt_rc_cells_0[2u * i + 1u].y, fixed_rgb.y);
			atomicAdd(rt_rc_cells_0[2u * i + 1u].z, fixed_rgb.z);
		}
		return;
	}
}

// Average radiance of the cell of p_world_pos in the previous frame's buffer. w = 1 when the cell has samples, else 0.
// r_state: 0 found, 1 not found and a free slot ended the probe sequence (nothing was ever written for this cell),
// 2 not found and every probed slot belongs to other cells (lost to collisions). Only the debug view uses it.
vec4 rt_rc_lookup_prev_state(vec3 p_world_pos, out uint r_state) {
	ivec3 cell = rt_rc_cell(p_world_pos);
	uint index = rt_rc_index(cell);
	uint key = rt_rc_key(cell);
	bool parity = rt_rc_write_parity();
	r_state = 2u;
	for (uint probe = 0u; probe < RT_RC_PROBES; probe++) {
		uint i = (index + probe) & (RT_RC_CELL_COUNT - 1u);
		uvec4 head;
		uvec4 sum;
		if (parity) {
			head = rt_rc_cells_0[2u * i];
			sum = rt_rc_cells_0[2u * i + 1u];
		} else {
			head = rt_rc_cells_1[2u * i];
			sum = rt_rc_cells_1[2u * i + 1u];
		}
		if (head.x == key && head.y != 0u) {
			r_state = 0u;
			return vec4(vec3(sum.xyz) / (RT_RC_FIXED * float(head.y)), 1.0);
		}
		if (head.x == 0u) {
			r_state = 1u;
			return vec4(0.0);
		}
	}
	return vec4(0.0);
}

vec4 rt_rc_lookup_prev(vec3 p_world_pos) {
	uint state;
	return rt_rc_lookup_prev_state(p_world_pos, state);
}
#endif

#ifdef RT_LIGHT_REUSE_ENABLED
// Light reservoirs of the primary hits, one texel per pixel, two frames. See lights_evaluate_direct_lighting_reuse().
layout(set = 0, binding = 42, rgba32ui) uniform uimage2D rt_reservoirs_0;
layout(set = 0, binding = 43, rgba32ui) uniform uimage2D rt_reservoirs_1;

// A frame writes the image selected by its parity and reads the other one.
uvec4 rt_reservoir_load_prev(ivec2 p_pixel) {
	return get_rt_param(RT_PARAM_LIGHT_REUSE_PARITY) < 0.5 ? imageLoad(rt_reservoirs_1, p_pixel) : imageLoad(rt_reservoirs_0, p_pixel);
}

void rt_reservoir_store_cur(ivec2 p_pixel, uvec4 p_value) {
	if (get_rt_param(RT_PARAM_LIGHT_REUSE_PARITY) < 0.5) {
		imageStore(rt_reservoirs_0, p_pixel, p_value);
	} else {
		imageStore(rt_reservoirs_1, p_pixel, p_value);
	}
}
#endif

#ifdef DLSS_RR_ENABLED
layout(set = 0, binding = 9, rgba16f) uniform image2D dlss_rr_diffuse_albedo;
layout(set = 0, binding = 10, rgba16f) uniform image2D dlss_rr_specular_albedo;
layout(set = 0, binding = 11, rgba16f) uniform image2D dlss_rr_normal_roughness;
layout(set = 0, binding = 12, rg16f) uniform image2D dlss_rr_specular_motion_vectors;

// Share of a surface's reflectance leaving through the specular lobe, by Rec. 709 luminance.
float dlss_rr_specular_share(vec3 p_diffuse, vec3 p_specular) {
	const vec3 rec709 = vec3(0.2126, 0.7152, 0.0722);
	float specular = dot(p_specular, rec709);
	return specular / max(specular + dot(p_diffuse, rec709), 0.0001);
}

void dlss_rr_write_specular_motion_vector(vec2 p_mv) {
	imageStore(dlss_rr_specular_motion_vectors, ivec2(gl_LaunchIDEXT.xy), vec4(p_mv, 0.0, 0.0));
}

// DLSS-RR handles near-black albedo; unlike NRD's 0.04 floor, a metal's diffuse must stay ~0 or RR
// filters part of its reflection as diffuse. Only both guides at zero is invalid (RTXPT floor).
#define DLSS_RR_MIN_ALBEDO 0.0001
void dlss_rr_write_albedo_guides(vec3 p_diffuse, vec3 p_specular) {
	ivec2 pixel = ivec2(gl_LaunchIDEXT.xy);
	vec3 diffuse = clamp(p_diffuse, vec3(0.0), vec3(1.0));
	vec3 specular = clamp(p_specular, vec3(0.0), vec3(1.0));
	if (dot(diffuse + specular, vec3(1.0 / 3.0)) < DLSS_RR_MIN_ALBEDO) {
		diffuse += DLSS_RR_MIN_ALBEDO;
	}
	imageStore(dlss_rr_diffuse_albedo, pixel, vec4(diffuse, 1.0));
	imageStore(dlss_rr_specular_albedo, pixel, vec4(specular, 1.0));
}
#endif

// Binding 14 is reserved for GlobalShaderUniformData (declared above).
// Samplers occupy 16-27 (see raytracing_samplers_inc.glsl); velocity sits at
// the first free slot past them so we do not collide with either.
layout(set = 0, binding = 28, rg16f) uniform image2D rt_velocity_image;
layout(set = 0, binding = 15, r32f) uniform image2D rt_depth_image;

#ifdef DLSS_RR_ENABLED
// Reflection through a plane with unit normal p_n; the sign of p_n does not matter.
mat3 dlss_rr_householder(vec3 p_n) {
	return mat3(1.0) - 2.0 * outerProduct(p_n, p_n);
}

// Primary surface replacement: writes motion and albedo guides of a surface seen through the primary
// mirror (and any mirrors after it, p_chain_throughput). Depth and normal/roughness stay the mirror's,
// texture-modulated roughness flips replacement per texel and replaced depth would tear there.
// Reads the primary mirror's albedos back from this pixel's guides, so it must run before anything
// else overwrites them.
void dlss_rr_write_replaced_guides(vec3 p_virtual_pos, vec3 p_virtual_motion, vec3 p_chain_throughput,
		vec3 p_hit_diffuse, vec3 p_hit_specular) {
	ivec2 pixel = ivec2(gl_LaunchIDEXT.xy);
	vec3 own_diffuse = imageLoad(dlss_rr_diffuse_albedo, pixel).rgb;
	vec3 own_specular = imageLoad(dlss_rr_specular_albedo, pixel).rgb;
	vec2 mv = rt_motion_vector(p_virtual_pos, p_virtual_pos + p_virtual_motion);
	dlss_rr_write_specular_motion_vector(mv);
	imageStore(rt_velocity_image, pixel, vec4(mv, 0.0, 0.0));
	// Seen through the chain, the reflected surface is scaled by its throughput; the mirror's own
	// diffuse stays on top and its specular hands over by its specular share.
	vec3 throughput = own_specular * p_chain_throughput;
	dlss_rr_write_albedo_guides(throughput * p_hit_diffuse + own_diffuse,
			mix(own_specular, throughput * p_hit_specular, dlss_rr_specular_share(own_diffuse, own_specular)));
}
#endif

#endif // !RT_STAGE_ANY_HIT

// Shared hitAttributeEXT layout for all hit-group stages.
// Vulkan requires every shader in a hit group to agree on this layout.
#if defined(RT_STAGE_CLOSEST_HIT) || defined(RT_STAGE_ANY_HIT) || defined(RT_STAGE_INTERSECTION)
struct HitAttribs {
	vec2 bary_or_uv;
#ifdef ENABLE_INTERSECTION_SHADERS
	uint packed_normal; // xyz: snorm8 normal,  w: delta.x FP16 low byte.
	uint packed_tangent; // xyz: snorm8 tangent, w: delta.x FP16 high byte.
	uint prev_pos_delta_yz; // packHalf2x16(delta.y, delta.z).
#endif
};
hitAttributeEXT HitAttribs hit_attribs;
#endif
