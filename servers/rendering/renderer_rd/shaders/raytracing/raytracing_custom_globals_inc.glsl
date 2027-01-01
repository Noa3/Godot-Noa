// Custom shader globals for RT hit groups (closest-hit and any-hit).
// Include under #ifdef RT_CUSTOM_HIT_GROUP, outside main().
// Requires: bindless_textures[] and rt_entry_material() already declared.

layout(buffer_reference, std140) readonly buffer CustomMaterialUniforms{
	/* RT_CUSTOM_UNIFORM_MEMBERS */
};

// Shared vertex/fragment built-ins at global scope so that the vertex function,
// texture #defines, and fragment_globals functions can all access them.
// Assigned to real hit values in main() before use.
CustomMaterialUniforms material = CustomMaterialUniforms(uint64_t(0));
MaterialData rt_mat; // Assigned in main() before rt_run_fragment_shader() is called.
vec3 vertex = vec3(0.0);
vec3 normal = vec3(0.0, 0.0, 1.0);
vec3 tangent = vec3(1.0, 0.0, 0.0);
vec3 binormal = vec3(0.0, 1.0, 0.0);
vec2 uv_interp = vec2(0.0);
vec2 uv2_interp = vec2(0.0);
vec4 color_interp = vec4(1.0);
vec3 view = vec3(0.0, 0.0, -1.0);
mat4 read_model_matrix = mat4(1.0);
mat3 model_normal_matrix = mat3(1.0);
// Writable so vertex code can override them (billboard shaders).
mat4 rt_modelview_matrix = mat4(1.0);
mat3 rt_modelview_normal_matrix = mat3(1.0);
mat4 read_view_matrix = mat4(1.0);
mat4 inv_view_matrix = mat4(1.0);
mat4 projection_matrix = mat4(1.0);
mat4 inv_projection_matrix = mat4(1.0);
float global_time = 0.0;
vec2 read_viewport_size = vec2(1.0);
bool rt_front_facing = true;
vec2 rt_screen_uv = vec2(0.0);
vec4 rt_frag_coord = vec4(0.0);
float alpha_antialiasing_edge = 0.0;
vec2 alpha_texture_coordinate = vec2(0.0);
// Vertex-stage built-ins with no RT equivalent; writes are discarded.
vec4 position = vec4(0.0);
vec4 instance_custom = vec4(0.0); // Filled by hit setup only when the material uses INSTANCE_CUSTOM.
float rt_point_size = 1.0;
int rt_instance_id = 0;
int rt_vertex_id = 0;
float roughness = 0.5;
uvec4 bone_attrib = uvec4(0);
vec4 weight_attrib = vec4(0.0);
vec4 custom0_attrib = vec4(0.0);
vec4 custom1_attrib = vec4(0.0);
vec4 custom2_attrib = vec4(0.0);
vec4 custom3_attrib = vec4(0.0);
vec3 eye_offset = vec3(0.0);
float global_prev_time = 0.0;

// Global so rt_run_fragment_shader() can `return` on discard and keep its outputs.
vec3 albedo = vec3(1.0);
float alpha = 1.0;
float metallic = 0.0;
float specular = 0.5;
vec3 emission = vec3(0.0);
float emission_indirect = 1.0;
vec3 normal_map = vec3(0.5, 0.5, 1.0);
float normal_map_depth = 1.0;
float ao = 1.0;
float ao_light_affect = 0.0;
// SUN_DIRECTION and SUN_SHADOW: ray tracing lights with real rays, so a sun self-shadow of a height map has no role here.
vec3 sun_direction = vec3(0.0);
float sun_shadow = 1.0;
vec3 backlight = vec3(0.0);
float sss_strength = 0.0;
float rim = 0.0;
float rim_tint = 0.0;
float clearcoat = 0.0;
float clearcoat_roughness = 0.0;
float anisotropy = 0.0;
vec2 anisotropy_flow = vec2(1.0, 0.0);
float alpha_scissor_threshold = -1.0; // Negative until the shader writes ALPHA_SCISSOR_THRESHOLD; 0 keeps every texel, as in raster.
float alpha_hash_scale = -1.0; // Negative until the shader writes ALPHA_HASH_SCALE.
vec3 light_vertex = vec3(0.0);
vec2 rt_point_coord = vec2(0.0);
float rt_depth = 0.0;
float premul_alpha = 1.0;
vec4 custom_radiance = vec4(0.0);
vec4 custom_irradiance = vec4(0.0);
vec4 transmittance_color = vec4(0.0);
float transmittance_depth = 0.0;
float transmittance_boost = 0.0;
// Strand hair parameters (render_mode rt_strand_hair): the generated fragment code fills them from the shader's uniforms.
// a = primary roughness, cuticle tilt (degrees), primary strength, transmission strength;
// b = secondary strength, diffuse strength, scatter, shadow leak.
vec4 rt_hair_a = vec4(0.3, 3.0, 1.0, 1.0);
vec4 rt_hair_b = vec4(1.0, 1.0, 0.5, 0.0);
bool rt_hair_tip_at_v_one = true;
vec4 rt_hair_c = vec4(0.0, 0.0, 1.0, 0.0); // x = strand variation, y = strand id, z = baked occlusion factor
// Raster-only builtin. FOG writes are discarded.
vec4 fog = vec4(0.0);

#ifndef ViewIndex
#define ViewIndex 0
#endif
#ifndef SHADER_SPACE_FAR
#define SHADER_SPACE_FAR 0.0
#endif

// Screen/depth textures are unavailable in RT -- alias to bindless slot 0
// so shaders that reference them still compile (reads return dummy values).
// Use SCENE_DEPTH instead of hint_depth_texture for correct RT behavior.
#define depth_buffer bindless_textures[0]
#define color_buffer bindless_textures[0]
#define normal_roughness_buffer bindless_textures[0]

// SCENE_DEPTH; far (0.0) except for primary transparent hits.
float rt_scene_depth = 0.0;

// No derivatives in hit shaders; non-zero keeps 1.0 / fwidth() finite.
const float RT_FWIDTH_EPSILON = 1e-6;

float rt_fwidth(float value) {
	return RT_FWIDTH_EPSILON;
}

vec2 rt_fwidth(vec2 value) {
	return vec2(RT_FWIDTH_EPSILON);
}

vec3 rt_fwidth(vec3 value) {
	return vec3(RT_FWIDTH_EPSILON);
}

vec4 rt_fwidth(vec4 value) {
	return vec4(RT_FWIDTH_EPSILON);
}

// ----------------------------------------------------------------------------
// Screen-space derivatives for hit shaders.
//
// Hit shaders run per ray, not per pixel quad, so dFdx()/dFdy() do not exist. The shader compiler
// redirects them here. For VERTEX, UV and UV2 the derivatives are rebuilt from the pixel footprint
// of the ray on the hit triangle (a ray differential); any other argument gets a tiny constant.
// The footprint comes from the camera projection and the hit distance, so it is exact for primary
// rays and an approximation for bounced rays (no ray cone growth). Orthographic cameras use the
// perspective formula. Values from vertex() that change UV or VERTEX are not followed.
// ----------------------------------------------------------------------------
const float RT_DERIV_MIN_DENOM = 0.05;

// Columns are the camera right, up and back axes in world space (view_matrix stores the rows of the view matrix).
mat3 rt_deriv_view_to_world() {
	return mat3(scene_data_block.data.view_matrix[0].xyz,
			scene_data_block.data.view_matrix[1].xyz,
			scene_data_block.data.view_matrix[2].xyz);
}

// Pixel footprint of this hit in world space for screen x (axis 0) or y (axis 1),
// as a displacement along the geometric plane of the triangle.
vec3 rt_deriv_world_dp(uint p_axis, vec3 p_geometric_normal_world) {
	mat3 view_to_world = rt_deriv_view_to_world();
	vec3 dir = normalize(gl_WorldRayDirectionEXT);
	vec3 axis_world = (p_axis == 0u) ? view_to_world[0] : -view_to_world[1];
	axis_world -= dir * dot(axis_world, dir);

	float alpha = 2.0 / (abs(scene_data_block.data.projection_matrix[1][1]) * float(max(gl_LaunchSizeEXT.y, 1u)));
	float denom = dot(p_geometric_normal_world, dir);
	denom = (denom >= 0.0 ? 1.0 : -1.0) * max(abs(denom), RT_DERIV_MIN_DENOM);
	return gl_HitTEXT * alpha * (axis_world - dir * (dot(p_geometric_normal_world, axis_world) / denom));
}

// Fills the view-space position derivative and the UV (or UV2) derivative of one screen axis.
void rt_deriv_hit(uint p_axis, bool p_use_uv2, out vec3 r_dp_view, out vec2 r_duv) {
	r_dp_view = vec3(RT_FWIDTH_EPSILON);
	r_duv = vec2(RT_FWIDTH_EPSILON);

	GeometryData geom = geometries[RT_HIT_GEOMETRY_IDX];
	uint i0, i1, i2;
	get_triangle_indices_ex(geom, uint(gl_PrimitiveID), i0, i1, i2);
	FloatBuffer vb = FloatBuffer(geom.vertex_address);
	uint stride_floats = geom.position_stride >> 2;
	vec3 p0 = vec3(vb.v[i0 * stride_floats], vb.v[i0 * stride_floats + 1u], vb.v[i0 * stride_floats + 2u]);
	vec3 p1 = vec3(vb.v[i1 * stride_floats], vb.v[i1 * stride_floats + 1u], vb.v[i1 * stride_floats + 2u]);
	vec3 p2 = vec3(vb.v[i2 * stride_floats], vb.v[i2 * stride_floats + 1u], vb.v[i2 * stride_floats + 2u]);
	vec3 e1 = p1 - p0;
	vec3 e2 = p2 - p0;
	vec3 ng_obj = cross(e1, e2);
	if (dot(ng_obj, ng_obj) < 1e-30) {
		return;
	}
	// Normals transform with the inverse transpose of object-to-world, i.e. the transposed world-to-object rotation.
	vec3 ng_world = normalize(ng_obj * mat3(gl_WorldToObjectEXT));

	vec3 dp_world = rt_deriv_world_dp(p_axis, ng_world);
	r_dp_view = transpose(rt_deriv_view_to_world()) * dp_world;

	vec3 dp_obj = mat3(gl_WorldToObjectEXT) * dp_world;
	vec2 uv0, uv1, uv2;
	if (p_use_uv2) {
		uv0 = fetch_uv2(geom, i0, i1, i2, vec3(1.0, 0.0, 0.0));
		uv1 = fetch_uv2(geom, i0, i1, i2, vec3(0.0, 1.0, 0.0));
		uv2 = fetch_uv2(geom, i0, i1, i2, vec3(0.0, 0.0, 1.0));
	} else {
		uv0 = fetch_uv(geom, i0, i1, i2, vec3(1.0, 0.0, 0.0));
		uv1 = fetch_uv(geom, i0, i1, i2, vec3(0.0, 1.0, 0.0));
		uv2 = fetch_uv(geom, i0, i1, i2, vec3(0.0, 0.0, 1.0));
	}
	float g11 = dot(e1, e1);
	float g12 = dot(e1, e2);
	float g22 = dot(e2, e2);
	float det = g11 * g22 - g12 * g12;
	if (abs(det) < 1e-30) {
		return;
	}
	float r1 = dot(dp_obj, e1);
	float r2 = dot(dp_obj, e2);
	float a = (g22 * r1 - g12 * r2) / det;
	float b = (g11 * r2 - g12 * r1) / det;
	r_duv = a * (uv1 - uv0) + b * (uv2 - uv0);
}

// Direction of the strand (root to tip) in world space: the direction in which UV.y grows on the hit triangle. The
// strand hair shader of the rasterizer derives it from the derivatives of UV.y, which is the same direction.
vec3 rt_hair_strand_tangent(vec3 p_fallback) {
	GeometryData geom = geometries[RT_HIT_GEOMETRY_IDX];
	uint i0, i1, i2;
	get_triangle_indices_ex(geom, uint(gl_PrimitiveID), i0, i1, i2);
	FloatBuffer vb = FloatBuffer(geom.vertex_address);
	uint stride_floats = geom.position_stride >> 2;
	vec3 p0 = vec3(vb.v[i0 * stride_floats], vb.v[i0 * stride_floats + 1u], vb.v[i0 * stride_floats + 2u]);
	vec3 p1 = vec3(vb.v[i1 * stride_floats], vb.v[i1 * stride_floats + 1u], vb.v[i1 * stride_floats + 2u]);
	vec3 p2 = vec3(vb.v[i2 * stride_floats], vb.v[i2 * stride_floats + 1u], vb.v[i2 * stride_floats + 2u]);
	vec2 uv0 = fetch_uv(geom, i0, i1, i2, vec3(1.0, 0.0, 0.0));
	vec2 uv1 = fetch_uv(geom, i0, i1, i2, vec3(0.0, 1.0, 0.0));
	vec2 uv2 = fetch_uv(geom, i0, i1, i2, vec3(0.0, 0.0, 1.0));
	vec3 e1 = p1 - p0;
	vec3 e2 = p2 - p0;
	vec2 d1 = uv1 - uv0;
	vec2 d2 = uv2 - uv0;
	float det = d1.x * d2.y - d1.y * d2.x;
	if (abs(det) < 1e-20) {
		return p_fallback;
	}
	vec3 dp_dv = (e2 * d1.x - e1 * d2.x) / det;
	vec3 t = mat3(gl_ObjectToWorldEXT) * dp_dv;
	if (dot(t, t) < 1e-30) {
		return p_fallback;
	}
	return normalize(t) * (rt_hair_tip_at_v_one ? 1.0 : -1.0);
}

vec3 rt_dFdx_vertex(vec3 value) {
	vec3 dp;
	vec2 duv;
	rt_deriv_hit(0u, false, dp, duv);
	return dp;
}

vec3 rt_dFdy_vertex(vec3 value) {
	vec3 dp;
	vec2 duv;
	rt_deriv_hit(1u, false, dp, duv);
	return dp;
}

vec2 rt_dFdx_uv(vec2 value) {
	vec3 dp;
	vec2 duv;
	rt_deriv_hit(0u, false, dp, duv);
	return duv;
}

vec2 rt_dFdy_uv(vec2 value) {
	vec3 dp;
	vec2 duv;
	rt_deriv_hit(1u, false, dp, duv);
	return duv;
}

vec2 rt_dFdx_uv2(vec2 value) {
	vec3 dp;
	vec2 duv;
	rt_deriv_hit(0u, true, dp, duv);
	return duv;
}

vec2 rt_dFdy_uv2(vec2 value) {
	vec3 dp;
	vec2 duv;
	rt_deriv_hit(1u, true, dp, duv);
	return duv;
}

vec3 rt_fwidth_vertex(vec3 value) {
	return abs(rt_dFdx_vertex(value)) + abs(rt_dFdy_vertex(value));
}

vec2 rt_fwidth_uv(vec2 value) {
	return abs(rt_dFdx_uv(value)) + abs(rt_dFdy_uv(value));
}

vec2 rt_fwidth_uv2(vec2 value) {
	return abs(rt_dFdx_uv2(value)) + abs(rt_dFdy_uv2(value));
}

// Any other argument: a tiny constant, like rt_fwidth(), so divisions stay finite.
float rt_dFdx(float value) { return RT_FWIDTH_EPSILON; }
vec2 rt_dFdx(vec2 value) { return vec2(RT_FWIDTH_EPSILON); }
vec3 rt_dFdx(vec3 value) { return vec3(RT_FWIDTH_EPSILON); }
vec4 rt_dFdx(vec4 value) { return vec4(RT_FWIDTH_EPSILON); }
float rt_dFdy(float value) { return RT_FWIDTH_EPSILON; }
vec2 rt_dFdy(vec2 value) { return vec2(RT_FWIDTH_EPSILON); }
vec3 rt_dFdy(vec3 value) { return vec3(RT_FWIDTH_EPSILON); }
vec4 rt_dFdy(vec4 value) { return vec4(RT_FWIDTH_EPSILON); }

/* RT_CUSTOM_TEXTURE_DEFINES */
/* RT_CUSTOM_FRAGMENT_GLOBALS */

/* RT_CUSTOM_VERTEX_FUNCTION */
/* RT_CUSTOM_FRAGMENT_FUNCTION */
