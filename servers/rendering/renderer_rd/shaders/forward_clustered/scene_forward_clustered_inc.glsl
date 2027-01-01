#define M_PI 3.14159265359
#define M_TAU 6.28318530718
#define ROUGHNESS_MAX_LOD 5

#define MAX_VOXEL_GI_INSTANCES 8
#define MAX_VIEWS 2

#extension GL_KHR_shader_subgroup_ballot : enable
#extension GL_KHR_shader_subgroup_arithmetic : enable

#include "../cluster_data_inc.glsl"
#include "../decal_data_inc.glsl"
#include "../oct_inc.glsl"
#include "../scene_data_inc.glsl"

#if !defined(MODE_RENDER_DEPTH) || defined(MODE_RENDER_MATERIAL) || defined(MODE_RENDER_SDF) || defined(MODE_RENDER_NORMAL_ROUGHNESS) || defined(MODE_RENDER_VOXEL_GI) || defined(TANGENT_USED) || defined(NORMAL_MAP_USED) || defined(BENT_NORMAL_MAP_USED) || defined(LIGHT_ANISOTROPY_USED)
#ifndef NORMAL_USED
#define NORMAL_USED
#endif
#endif

#if !defined(TANGENT_USED) && (defined(NORMAL_MAP_USED) || defined(BENT_NORMAL_MAP_USED) || defined(LIGHT_ANISOTROPY_USED))
#define TANGENT_USED
#endif

layout(push_constant, std430) uniform DrawCall {
	uint instance_index;
	uint uv_offset;
	uint multimesh_motion_vectors_current_offset;
	uint multimesh_motion_vectors_previous_offset;
#ifdef UBERSHADER
	uint sc_packed_0;
	uint sc_packed_1;
	uint sc_packed_2;
	uint uc_packed_0;
#endif
}
draw_call;

/* Specialization Constants */

#ifdef UBERSHADER

#define POLYGON_CULL_DISABLED 0
#define POLYGON_CULL_FRONT 1
#define POLYGON_CULL_BACK 2

// Pull the constants from the draw call's push constants.
uint sc_packed_0() {
	return draw_call.sc_packed_0;
}

uint sc_packed_1() {
	return draw_call.sc_packed_1;
}

uint uc_cull_mode() {
	return (draw_call.uc_packed_0 >> 0) & 3U;
}

#else

// Pull the constants from the pipeline's specialization constants.
layout(constant_id = 0) const uint pso_sc_packed_0 = 0;
layout(constant_id = 1) const uint pso_sc_packed_1 = 0;

uint sc_packed_0() {
	return pso_sc_packed_0;
}

uint sc_packed_1() {
	return pso_sc_packed_1;
}

#endif

bool sc_use_forward_gi() {
	return ((sc_packed_0() >> 0) & 1U) != 0;
}

bool sc_use_light_projector() {
	return ((sc_packed_0() >> 1) & 1U) != 0;
}

bool sc_use_light_soft_shadows() {
	return ((sc_packed_0() >> 2) & 1U) != 0;
}

bool sc_use_directional_soft_shadows() {
	return ((sc_packed_0() >> 3) & 1U) != 0;
}

bool sc_decal_use_mipmaps() {
	return ((sc_packed_0() >> 4) & 1U) != 0;
}

bool sc_projector_use_mipmaps() {
	return ((sc_packed_0() >> 5) & 1U) != 0;
}

bool sc_use_depth_fog() {
	return ((sc_packed_0() >> 6) & 1U) != 0;
}

bool sc_use_lightmap_bicubic_filter() {
	return ((sc_packed_0() >> 7) & 1U) != 0;
}

uint sc_soft_shadow_samples() {
	return (sc_packed_0() >> 8) & 63U;
}

uint sc_penumbra_shadow_samples() {
	return (sc_packed_0() >> 14) & 63U;
}

uint sc_directional_soft_shadow_samples() {
	return (sc_packed_0() >> 20) & 63U;
}

uint sc_directional_penumbra_shadow_samples() {
	return (sc_packed_0() >> 26) & 63U;
}

bool sc_multimesh() {
	return ((sc_packed_1() >> 0) & 1U) != 0;
}

bool sc_multimesh_format_2d() {
	return ((sc_packed_1() >> 1) & 1U) != 0;
}

bool sc_multimesh_has_color() {
	return ((sc_packed_1() >> 2) & 1U) != 0;
}

bool sc_multimesh_has_custom_data() {
	return ((sc_packed_1() >> 3) & 1U) != 0;
}

bool sc_fog_use_legacy_blending() {
	return ((sc_packed_1() >> 4) & 1U) != 0;
}

bool sc_cluster_has_area_light() {
	return ((sc_packed_1() >> 5) & 1U) != 0;
}

bool sc_use_lightmap_specular() {
	return ((sc_packed_1() >> 6) & 1U) != 0;
}

bool sc_material_feedback() {
	return ((sc_packed_1() >> 7) & 1U) != 0;
}

// Material debug view (Environment.pathtracing_debug_mode value), 0 when disabled.
uint sc_material_debug_mode() {
	return (sc_packed_1() >> 8) & 31U;
}

// VOLUMETRIC_FOG_SAMPLING_* value.
uint sc_volumetric_fog_sampling() {
	return (sc_packed_1() >> 13) & 3U;
}

// Light Budget: number of stochastic light samples per pixel, 0 when disabled.
uint sc_light_budget_samples() {
	return (sc_packed_1() >> 15) & 7U;
}

// Light Budget: screen space shadows (depth pyramid of the last frame) for lights that have no shadow map.
bool sc_light_budget_screen_shadows() {
	return ((sc_packed_1() >> 18) & 1U) != 0;
}

float sc_luminance_multiplier() {
	// Not used in clustered renderer but we share some code with the mobile renderer that requires this.
	return 1.0;
}

layout(constant_id = 2) const bool sc_emulate_point_size = false;

#ifdef POINT_SIZE_USED

#define VERTEX_INDEX (sc_emulate_point_size ? gl_InstanceIndex : gl_VertexIndex)
#define INSTANCE_INDEX (sc_emulate_point_size ? (gl_VertexIndex / 6) : gl_InstanceIndex)

#else

#define VERTEX_INDEX gl_VertexIndex
#define INSTANCE_INDEX gl_InstanceIndex

#endif

#define REFLECTION_MULTIPLIER 1.0

#define SDFGI_MAX_CASCADES 8

/* Set 0: Base Pass (never changes) */

#include "../light_data_inc.glsl"

layout(set = 0, binding = 2) uniform sampler shadow_sampler;

#define INSTANCE_FLAGS_DYNAMIC (1 << 3)
#define INSTANCE_FLAGS_NON_UNIFORM_SCALE (1 << 4)
#define INSTANCE_FLAGS_USE_GI_BUFFERS (1 << 5)
#define INSTANCE_FLAGS_USE_SDFGI (1 << 6)
#define INSTANCE_FLAGS_USE_LIGHTMAP_CAPTURE (1 << 7)
#define INSTANCE_FLAGS_USE_LIGHTMAP (1 << 8)
#define INSTANCE_FLAGS_USE_SH_LIGHTMAP (1 << 9)
#define INSTANCE_FLAGS_USE_VOXEL_GI (1 << 10)
#define INSTANCE_FLAGS_PARTICLES (1 << 11)
#define INSTANCE_FLAGS_PARTICLE_TRAIL_SHIFT 16
#define INSTANCE_FLAGS_FADE_SHIFT 24
//3 bits of stride
#define INSTANCE_FLAGS_PARTICLE_TRAIL_MASK 0xFF

#define SCREEN_SPACE_EFFECTS_FLAGS_USE_SSAO (1 << 0)
#define SCREEN_SPACE_EFFECTS_FLAGS_USE_SSIL (1 << 1)
#define SCREEN_SPACE_EFFECTS_FLAGS_USE_SSR (1 << 2)
#define SCREEN_SPACE_EFFECTS_FLAGS_RESOLVE_SSR (1 << 3)
#define SCREEN_SPACE_EFFECTS_FLAGS_USE_SSCS (1 << 4)
#define SCREEN_SPACE_EFFECTS_FLAGS_USE_SDF_FAR_SHADOWS (1 << 5)

// Godot-Noa: bits of ImplementationData.shadow_flags.
#define SHADOW_FLAGS_RECEIVER_PLANE_BIAS (1 << 0)

layout(set = 0, binding = 3, std430) restrict readonly buffer OmniLights {
	LightData data[];
}
omni_lights;

layout(set = 0, binding = 4, std430) restrict readonly buffer SpotLights {
	LightData data[];
}
spot_lights;

layout(set = 0, binding = 5, std430) restrict readonly buffer AreaLights {
	LightData data[];
}
area_lights;

layout(set = 0, binding = 6, std430) restrict readonly buffer ReflectionProbeData {
	ReflectionData data[];
}
reflections;

layout(set = 0, binding = 7, std140) uniform DirectionalLights {
	DirectionalLightData data[MAX_DIRECTIONAL_LIGHT_DATA_STRUCTS];
}
directional_lights;

#define LIGHTMAP_FLAG_USE_DIRECTION 1
#define LIGHTMAP_FLAG_USE_SPECULAR_DIRECTION 2

#define LIGHTMAP_SHADOWMASK_MODE_NONE 0
#define LIGHTMAP_SHADOWMASK_MODE_REPLACE 1
#define LIGHTMAP_SHADOWMASK_MODE_OVERLAY 2
#define LIGHTMAP_SHADOWMASK_MODE_ONLY 3

struct Lightmap {
	mat3x4 normal_xform_and_specular_intensity; // "normal_xform" is the 3x3 matrix. "specular_intensity" is the 4th row of the 1st column.
	vec2 light_texture_size;
	float exposure_normalization;
	uint flags;
};

layout(set = 0, binding = 8, std140) restrict readonly buffer Lightmaps {
	Lightmap data[];
}
lightmaps;

struct LightmapCapture {
	vec4 sh[9];
};

layout(set = 0, binding = 9, std140) restrict readonly buffer LightmapCaptures {
	LightmapCapture data[];
}
lightmap_captures;

layout(set = 0, binding = 10) uniform texture2D decal_atlas;
layout(set = 0, binding = 11) uniform texture2D decal_atlas_srgb;

layout(set = 0, binding = 12, std430) restrict readonly buffer Decals {
	DecalData data[];
}
decals;

layout(set = 0, binding = 13, std430) restrict readonly buffer GlobalShaderUniformData {
	vec4 data[];
}
global_shader_uniforms;

struct SDFVoxelGICascadeData {
	vec3 position;
	float to_probe;
	ivec3 probe_world_offset;
	float to_cell; // 1/bounds * grid_size
	vec3 pad;
	float exposure_normalization;
};

layout(set = 0, binding = 14, std140) uniform SDFGI {
	vec3 grid_size;
	uint max_cascades;

	bool use_occlusion;
	int probe_axis_size;
	float probe_to_uvw;
	float normal_bias;

	vec3 lightprobe_tex_pixel_size;
	float energy;

	vec3 lightprobe_uv_offset;
	float y_mult;

	vec3 occlusion_clamp;
	uint pad3;

	vec3 occlusion_renormalize;
	uint pad4;

	vec3 cascade_probe_size;
	uint pad5;

	SDFVoxelGICascadeData cascades[SDFGI_MAX_CASCADES];
}
sdfgi;

layout(set = 0, binding = 15) uniform sampler DEFAULT_SAMPLER_LINEAR_WITH_MIPMAPS_CLAMP;

layout(set = 0, binding = 16) uniform texture2D best_fit_normal_texture;

layout(set = 0, binding = 17) uniform texture2D dfg;

layout(set = 0, binding = 18) uniform texture2D ltc_lut1;

layout(set = 0, binding = 19) uniform texture2D ltc_lut2;

layout(set = 0, binding = 20) uniform texture2D area_light_atlas;

layout(set = 0, binding = 21) uniform texture2DArray volumetric_fog_noise;
/* Set 1: Render Pass (changes per render pass) */

layout(set = 1, binding = 0, std140) uniform SceneDataBlock {
	SceneData data;
	SceneData prev_data;
}
scene_data_block;

struct ImplementationData {
	uint cluster_shift;
	uint cluster_width;
	uint cluster_type_size;
	uint max_cluster_element_count_div_32;

	uint ss_effects_flags;
	float ssao_light_affect;
	float ssao_ao_affect;
	float sdf_far_shadow_max_distance;

	mat4 sdf_to_bounds;

	ivec3 sdf_offset;
	float sdf_far_shadow_penumbra;

	ivec3 sdf_size;
	bool gi_upscale_for_msaa;

	bool volumetric_fog_enabled;
	float volumetric_fog_inv_length;
	float volumetric_fog_detail_spread;
	uint shadow_flags;

	mat4 depth_pyramid_from_view; // Current view space to the clip space the depth pyramid was built with.
	bool depth_pyramid_valid;
	float depth_pyramid_thickness;
	uint depth_pyramid_pad0;
	uint depth_pyramid_pad1;
};

layout(set = 1, binding = 1, std140) uniform ImplementationDataBlock {
	ImplementationData data;
}
implementation_data_block;

#define implementation_data implementation_data_block.data

struct InstanceData {
	mat3x4 transform;
	vec3 compressed_aabb_position;
	uint room_bits; // Godot-Noa: room isolation of reflection probes.
	vec3 compressed_aabb_size_pad; // Only .xyz is used. .w is padding.
	uint material_feedback_index; // Index into the material feedback buffer.
	vec4 uv_scale;
	uint flags;
	uint instance_uniforms_ofs; //base offset in global buffer for instance variables
	uint gi_offset; //GI information when using lightmapping (VCT or lightmap index)
	uint layer_mask;
	mat3x4 prev_transform;
	vec4 lightmap_uv_scale;
#ifdef USE_DOUBLE_PRECISION
	vec4 model_precision;
	vec4 prev_model_precision;
#endif
};

layout(set = 1, binding = 2, std430) buffer restrict readonly InstanceDataBuffer {
	InstanceData data[];
}
instances;

#ifdef USE_RADIANCE_OCTMAP_ARRAY

layout(set = 1, binding = 3) uniform texture2DArray radiance_octmap;

#else

layout(set = 1, binding = 3) uniform texture2D radiance_octmap;

#endif

layout(set = 1, binding = 4) uniform texture2DArray reflection_atlas;

layout(set = 1, binding = 5) uniform texture2D shadow_atlas;

layout(set = 1, binding = 6) uniform texture2D directional_shadow_atlas;

layout(set = 1, binding = 7) uniform texture2DArray lightmap_textures[MAX_LIGHTMAP_TEXTURES * 2];

layout(set = 1, binding = 8) uniform texture3D voxel_gi_textures[MAX_VOXEL_GI_INSTANCES];

layout(set = 1, binding = 9, std430) buffer restrict readonly ClusterBuffer {
	uint data[];
}
cluster_buffer;

layout(set = 1, binding = 10) uniform sampler decal_sampler;

layout(set = 1, binding = 11) uniform sampler light_projector_sampler;

layout(set = 1, binding = 12 + 0) uniform sampler SAMPLER_NEAREST_CLAMP;
layout(set = 1, binding = 12 + 1) uniform sampler SAMPLER_LINEAR_CLAMP;
layout(set = 1, binding = 12 + 2) uniform sampler SAMPLER_NEAREST_WITH_MIPMAPS_CLAMP;
layout(set = 1, binding = 12 + 3) uniform sampler SAMPLER_LINEAR_WITH_MIPMAPS_CLAMP;
layout(set = 1, binding = 12 + 4) uniform sampler SAMPLER_NEAREST_WITH_MIPMAPS_ANISOTROPIC_CLAMP;
layout(set = 1, binding = 12 + 5) uniform sampler SAMPLER_LINEAR_WITH_MIPMAPS_ANISOTROPIC_CLAMP;
layout(set = 1, binding = 12 + 6) uniform sampler SAMPLER_NEAREST_REPEAT;
layout(set = 1, binding = 12 + 7) uniform sampler SAMPLER_LINEAR_REPEAT;
layout(set = 1, binding = 12 + 8) uniform sampler SAMPLER_NEAREST_WITH_MIPMAPS_REPEAT;
layout(set = 1, binding = 12 + 9) uniform sampler SAMPLER_LINEAR_WITH_MIPMAPS_REPEAT;
layout(set = 1, binding = 12 + 10) uniform sampler SAMPLER_NEAREST_WITH_MIPMAPS_ANISOTROPIC_REPEAT;
layout(set = 1, binding = 12 + 11) uniform sampler SAMPLER_LINEAR_WITH_MIPMAPS_ANISOTROPIC_REPEAT;

#ifdef MODE_RENDER_SDF

layout(r16ui, set = 1, binding = 24) uniform restrict writeonly uimage3D albedo_volume_grid;
layout(r32ui, set = 1, binding = 25) uniform restrict writeonly uimage3D emission_grid;
layout(r32ui, set = 1, binding = 26) uniform restrict writeonly uimage3D emission_aniso_grid;
layout(r32ui, set = 1, binding = 27) uniform restrict uimage3D geom_facing_grid;

//still need to be present for shaders that use it, so remap them to something
#define depth_buffer shadow_atlas
#define color_buffer shadow_atlas
#define normal_roughness_buffer shadow_atlas

#define multiviewSampler sampler2D
#else

#ifdef USE_MULTIVIEW
layout(set = 1, binding = 24) uniform texture2DArray depth_buffer;
layout(set = 1, binding = 25) uniform texture2DArray color_buffer;
layout(set = 1, binding = 26) uniform texture2DArray normal_roughness_buffer;
layout(set = 1, binding = 27) uniform texture2DArray ao_buffer;
layout(set = 1, binding = 28) uniform texture2DArray ambient_buffer;
layout(set = 1, binding = 29) uniform texture2DArray reflection_buffer;
#ifdef TRANSLUCENT_AMBIENT
layout(set = 1, binding = 41) uniform texture2DArray ambient_back_buffer;
#endif
#define multiviewSampler sampler2DArray
#else // USE_MULTIVIEW
layout(set = 1, binding = 24) uniform texture2D depth_buffer;
layout(set = 1, binding = 25) uniform texture2D color_buffer;
layout(set = 1, binding = 26) uniform texture2D normal_roughness_buffer;
layout(set = 1, binding = 27) uniform texture2D ao_buffer;
layout(set = 1, binding = 28) uniform texture2D ambient_buffer;
layout(set = 1, binding = 29) uniform texture2D reflection_buffer;
#ifdef TRANSLUCENT_AMBIENT
layout(set = 1, binding = 41) uniform texture2D ambient_back_buffer;
#endif
#define multiviewSampler sampler2D
#endif
layout(set = 1, binding = 30) uniform texture2DArray sdfgi_lightprobe_texture;
layout(set = 1, binding = 31) uniform texture3D sdfgi_occlusion_cascades;

struct VoxelGIData {
	mat4 xform; // 64 - 64

	vec3 bounds; // 12 - 76
	float dynamic_range; // 4 - 80

	float bias; // 4 - 84
	float normal_bias; // 4 - 88
	bool blend_ambient; // 4 - 92
	uint mipmaps; // 4 - 96

	vec3 octree_size; // 12 - 108
	float exposure_normalization; // 4 - 112
};

layout(set = 1, binding = 32, std140) uniform VoxelGIs {
	VoxelGIData data[MAX_VOXEL_GI_INSTANCES];
}
voxel_gi_instances;

layout(set = 1, binding = 33) uniform texture3D volumetric_fog_texture;

#ifdef USE_MULTIVIEW
layout(set = 1, binding = 34) uniform texture2DArray ssil_buffer;
layout(set = 1, binding = 35) uniform texture2DArray ssr_buffer;
layout(set = 1, binding = 36) uniform texture2DArray ssr_mip_level_buffer;
layout(set = 1, binding = 37) uniform texture2DArray sscs_buffer;
#else
layout(set = 1, binding = 34) uniform texture2D ssil_buffer;
layout(set = 1, binding = 35) uniform texture2D ssr_buffer;
layout(set = 1, binding = 36) uniform texture2D ssr_mip_level_buffer;
layout(set = 1, binding = 37) uniform texture2DArray sscs_buffer;
#endif // USE_MULTIVIEW

#ifdef LIGHT_BUDGET_ENABLED
// Farthest-depth chain of the last frame (DepthPyramid::KIND_FARTHEST), for Light Budget screen space shadows.
#ifdef USE_MULTIVIEW
layout(set = 1, binding = 42) uniform texture2DArray depth_pyramid_buffer;
#else
layout(set = 1, binding = 42) uniform texture2D depth_pyramid_buffer;
#endif
#endif
// Godot-Noa: the probes of the nearest lightmaps resampled on a grid, for the per pixel light of moving objects (see LightStorage::lightmap_get_probe_grid()).
layout(set = 1, binding = 43) uniform texture3D lightmap_probe_grids[MAX_LIGHTMAP_GRIDS];

struct LightmapGrid {
	vec4 world_to_unit[3]; // The world position in the unit cube of the lightmap bounds.
	vec4 normal_xform[3]; // The world normal in lightmap space.
	vec4 size_and_valid; // xyz: cells of the grid, w: 1 for a used entry.
};

layout(set = 1, binding = 44, std430) restrict readonly buffer LightmapGrids {
	LightmapGrid data[MAX_LIGHTMAP_GRIDS];
}
lightmap_grids;

// Godot-Noa: diffuse light from 9 SH coefficients (27 numbers, red green blue each) in the direction n.
vec3 lightmap_probe_sh_diffuse(float f[28], vec3 n) {
	const float c[5] = float[](0.886227, 1.023327, 0.858086, 0.247708, 0.429043);
	vec3 sh0 = vec3(f[0], f[1], f[2]);
	vec3 sh1 = vec3(f[3], f[4], f[5]);
	vec3 sh2 = vec3(f[6], f[7], f[8]);
	vec3 sh3 = vec3(f[9], f[10], f[11]);
	vec3 sh4 = vec3(f[12], f[13], f[14]);
	vec3 sh5 = vec3(f[15], f[16], f[17]);
	vec3 sh6 = vec3(f[18], f[19], f[20]);
	vec3 sh7 = vec3(f[21], f[22], f[23]);
	vec3 sh8 = vec3(f[24], f[25], f[26]);
	return c[0] * sh0 + c[1] * sh1 * n.y + c[1] * sh2 * n.z + c[1] * sh3 * n.x + c[2] * sh4 * n.x * n.y + c[2] * sh5 * n.y * n.z + c[3] * sh6 * (3.0 * n.z * n.z - 1.0) + c[2] * sh7 * n.x * n.z + c[4] * sh8 * (n.x * n.x - n.y * n.y);
}

// Godot-Noa: SDFGI distance field cascades, used for shadows beyond the shadow map range.
layout(set = 1, binding = 39) uniform texture3D sdfgi_sdf_cascades[SDFGI_MAX_CASCADES];

// Godot-Noa: simple shapes that stand in for moving objects (SDFShadowProxy3D). They are given in world space relative to the
// camera and each one is a world to local transform plus its shape: x = type (0 box, 1 sphere, 2 capsule), y z w = size.
#define SDF_PROXY_MAX 32
struct SDFProxy {
	vec4 inv_row0;
	vec4 inv_row1;
	vec4 inv_row2;
	vec4 shape;
};

layout(set = 1, binding = 40, std430) restrict readonly buffer SDFProxies {
	uvec4 header; // x = number of proxies.
	SDFProxy data[SDF_PROXY_MAX];
}
sdf_proxies;

// Signed distance in meters from p_pos (world space relative to the camera) to proxy p_index. Negative inside.
float sdf_proxy_distance(uint p_index, vec3 p_pos) {
	vec3 local = vec3(dot(sdf_proxies.data[p_index].inv_row0.xyz, p_pos) + sdf_proxies.data[p_index].inv_row0.w,
			dot(sdf_proxies.data[p_index].inv_row1.xyz, p_pos) + sdf_proxies.data[p_index].inv_row1.w,
			dot(sdf_proxies.data[p_index].inv_row2.xyz, p_pos) + sdf_proxies.data[p_index].inv_row2.w);
	vec4 shape = sdf_proxies.data[p_index].shape;
	if (shape.x < 0.5) {
		vec3 q = abs(local) - shape.yzw;
		return length(max(q, vec3(0.0))) + min(max(q.x, max(q.y, q.z)), 0.0);
	} else if (shape.x < 1.5) {
		return length(local) - shape.y;
	}
	// Capsule along Y: shape.y = radius, shape.z = half length of the straight part.
	local.y -= clamp(local.y, -shape.z, shape.z);
	return length(local) - shape.y;
}

// Distance to the nearest surface in SDFGI cells, read from one cascade.
// The cascade index is a switch on constants because indexing the array with a per-pixel value is not allowed.
float sdfgi_far_shadow_sample(uint p_cascade, vec3 p_uvw) {
#define SDFGI_FAR_SHADOW_CASE(m_i) \
	case m_i: \
		return textureLod(sampler3D(sdfgi_sdf_cascades[m_i], SAMPLER_LINEAR_CLAMP), p_uvw, 0.0).r * 255.0 - 1.0;
	switch (p_cascade) {
		SDFGI_FAR_SHADOW_CASE(0)
		SDFGI_FAR_SHADOW_CASE(1)
		SDFGI_FAR_SHADOW_CASE(2)
		SDFGI_FAR_SHADOW_CASE(3)
		SDFGI_FAR_SHADOW_CASE(4)
		SDFGI_FAR_SHADOW_CASE(5)
		SDFGI_FAR_SHADOW_CASE(6)
		SDFGI_FAR_SHADOW_CASE(7)
	}
	return 255.0;
#undef SDFGI_FAR_SHADOW_CASE
}

// Finest SDFGI cascade that contains p_pos, keeping two cells away from its border (the outermost texels of a cascade are not reliable). Returns max_cascades if there is none.
// The search starts at p_first, because a ray towards the light rarely moves into a finer cascade than the one before.
uint sdfgi_far_shadow_cascade(vec3 p_pos, uint p_first, out vec3 r_cell_pos) {
	for (uint i = p_first; i < sdfgi.max_cascades; i++) {
		vec3 q = (p_pos - sdfgi.cascades[i].position) * sdfgi.cascades[i].to_cell;
		if (all(greaterThan(q, vec3(2.0))) && all(lessThan(q, sdfgi.grid_size - 2.0))) {
			r_cell_pos = q;
			return i;
		}
	}
	r_cell_pos = vec3(0.0);
	return sdfgi.max_cascades;
}

// Soft shadow for a directional light, found by sphere tracing the SDFGI distance field towards the light.
// p_pos, p_dir and p_normal are in camera-aligned world space with the SDFGI y scale already applied.
// p_dir points to the light. p_penumbra is the tangent of the half angle of the light.
// The soft edge comes from how close the ray passes to the nearest surface compared to how far it has travelled.
// The distance field only knows whole cells, so it cannot tell the surface being shaded from a nearby occluder.
// Where the nearest surface is as close as the plane of the shaded surface itself, it is taken to be that surface and ignored.
float sdfgi_far_shadow(vec3 p_pos, vec3 p_dir, vec3 p_normal, float p_max_distance, float p_penumbra) {
	const int MAX_STEPS = 40;
	uint proxy_count = min(sdf_proxies.header.x, uint(SDF_PROXY_MAX));

	// A surface that faces away from the light is dark anyway, do not trace it.
	if (dot(p_normal, p_dir) <= 0.0) {
		return 1.0;
	}

	vec3 cell_pos;
	uint cascade = sdfgi_far_shadow_cascade(p_pos, 0u, cell_pos);
	if (cascade >= sdfgi.max_cascades) {
		return 1.0; // Outside of the distance field.
	}

	// Fade the shadow out towards the border of the outermost cascade, where the field ends and the shadow would stop abruptly.
	float coverage = 1.0;
	if (cascade == sdfgi.max_cascades - 1u) {
		vec3 inner = min(cell_pos, sdfgi.grid_size - cell_pos);
		coverage = smoothstep(1.0, sdfgi.grid_size.x * 0.2, min(inner.x, min(inner.y, inner.z)));
	}

	float pixel_cell_size = 1.0 / sdfgi.cascades[cascade].to_cell;
	// Lift off the surface a little so it does not shadow itself. The shadow then starts at the foot of an object.
	vec3 origin = p_pos + p_normal * (pixel_cell_size * 0.75);

	// A proxy that the shaded point is on or next to is the object's own shape and must not shadow it.
	// The mask has one bit per proxy that does count.
	uint proxy_mask = 0u;
	float proxy_skin = 0.5 + pixel_cell_size;
	for (uint i = 0u; i < proxy_count; i++) {
		vec3 world_pos = vec3(p_pos.x, p_pos.y / sdfgi.y_mult, p_pos.z);
		if (sdf_proxy_distance(i, world_pos) > proxy_skin) {
			proxy_mask |= (1u << i);
		}
	}

	float shadow = 1.0;
	float previous_lit = 1.0;
	float t = pixel_cell_size * 0.25;

	for (int step = 0; step < MAX_STEPS; step++) {
		vec3 pos = origin + p_dir * t;

		cascade = sdfgi_far_shadow_cascade(pos, uint(max(int(cascade) - 1, 0)), cell_pos);
		if (cascade >= sdfgi.max_cascades) {
			break; // Left the distance field: nothing more to find.
		}

		float cell_size = 1.0 / sdfgi.cascades[cascade].to_cell;
		float d = sdfgi_far_shadow_sample(cascade, cell_pos / sdfgi.grid_size) * cell_size;

		// Is the nearest surface only the shaded surface itself? Its plane is dot(pos - p_pos, p_normal) away.
		float plane_distance = dot(pos - p_pos, p_normal);
		float own = smoothstep(plane_distance - 2.0 * cell_size, plane_distance - cell_size, d);

		// The edge is at least two cells wide: the field stores whole cell distances, so a narrower edge shows the cells as steps.
		float lit = mix(clamp(d / max(t * p_penumbra, cell_size * 2.0), 0.0, 1.0), 1.0, own);

		// An occluder has to show in two samples in a row. The field has thin spikes that are one sample wide
		// and would draw dark dashes on open ground.
		shadow = min(shadow, max(lit, previous_lit));
		previous_lit = lit;

		// The proxies are exact, so they need no two-sample rule. Distances are in meters, the field in the scaled space.
		float proxy_d = 1e10;
		if (proxy_mask != 0u) {
			vec3 world_pos = vec3(pos.x, pos.y / sdfgi.y_mult, pos.z);
			for (uint i = 0u; i < proxy_count; i++) {
				if ((proxy_mask & (1u << i)) != 0u) {
					proxy_d = min(proxy_d, sdf_proxy_distance(i, world_pos));
				}
			}
			proxy_d *= min(1.0, sdfgi.y_mult);
			shadow = min(shadow, clamp(proxy_d / max(t * p_penumbra, cell_size), 0.0, 1.0));
		}

		if (shadow < 0.01) {
			break;
		}

		t += max(min(d, proxy_d), cell_size * 0.5);

		if (t > p_max_distance) {
			break;
		}
	}

	shadow = shadow * shadow * (3.0 - 2.0 * shadow);
	return mix(1.0, shadow, coverage);
}

#endif

vec4 normal_roughness_compatibility(vec4 p_normal_roughness) {
	float roughness = p_normal_roughness.w;
	if (roughness > 0.5) {
		roughness = 1.0 - roughness;
	}
	roughness /= (127.0 / 255.0);
	return vec4(normalize(p_normal_roughness.xyz * 2.0 - 1.0) * 0.5 + 0.5, roughness);
}

// https://google.github.io/filament/Filament.html#toc5.3.4.7
// Note: We have an inverted Y-axis in the DFG; therefore, the roughness value must be inverted.
vec2 prefiltered_dfg(float lod, float NoV) {
	return textureLod(sampler2D(dfg, SAMPLER_LINEAR_CLAMP), vec2(NoV, 1.0 - lod), 0.0).rg;
}

// Compute multiscatter compensation
// https://google.github.io/filament/Filament.html#listing_energycompensationimpl
vec3 get_energy_compensation(vec3 f0, float env) {
	return 1.0 + f0 * (1.0 / env - 1.0);
}

#ifdef TEXTURE_STREAMING
// Texture streaming material feedback buffer access
layout(set = 1, binding = 38, std430) buffer restrict MaterialFeedbackBuffer {
	uint data[];
}
material_feedback;
#endif

/* Set 2 Skeleton & Instancing (can change per item) */

layout(set = 2, binding = 0, std430) restrict readonly buffer Transforms {
	vec4 data[];
}
transforms;

/* Set 3 User Material */
